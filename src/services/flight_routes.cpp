#include "services/flight_routes.h"

#include <Arduino.h>
#include <ArduinoJson.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "services/https_json.h"

namespace services::routes {

namespace {

constexpr char kApiBase[] = "https://api.adsbdb.com/v0/callsign/";
/** One entry per aircraft the feed can list at once; departed aircraft are
 *  evicted first (oldest last_seen). */
constexpr size_t kCacheSize = adsb::kMaxAircraft;
constexpr size_t kMaxCandidates = 8;
/** Network or server error: try that callsign again after this long. */
constexpr unsigned long kRetryAfterErrorMs = 2UL * 60UL * 1000UL;
/** HTTP 429: adsbdb blocks for 1-5 minutes, so stop asking for 5. */
constexpr unsigned long kBackoffAfterRateLimitMs = 5UL * 60UL * 1000UL;
/** Network or 5xx error: pause all lookups this long, so an adsbdb outage
 *  doesn't add a connect timeout to every fetch cycle. */
constexpr unsigned long kBackoffAfterErrorMs = 60UL * 1000UL;
/** Answers (found or not) are refreshed after this long, in case the
 *  database learns the flight or the airline reuses the number. */
constexpr unsigned long kEntryMaxAgeMs = 12UL * 60UL * 60UL * 1000UL;
constexpr float kPlausibleDetourFactor = 1.2f;
constexpr float kPlausibleSlackKm = 100.0f;
constexpr float kHeadingCheckMinKnots = 80.0f;
constexpr float kHeadingCheckMinKm = 80.0f;
constexpr float kHeadingToleranceDeg = 100.0f;
/** Origin check: only beyond this distance from the destination (arrivals get
 *  vectored around near it) and with the origin this far away. */
constexpr float kOriginCheckMinFromDestKm = 30.0f;
constexpr float kOriginCheckMinKm = 80.0f;
/** Flying within this angle of the bearing back to the origin = backwards. */
constexpr float kTowardOriginDeg = 80.0f;

/** On-demand charter and fractional operators: their flight numbers don't
 *  stand for fixed routes. NetJets (US, Europe), Flexjet, XO, Jet Linx,
 *  Executive Jet Management, VistaJet, Cobalt Air (PlaneSense), Solairus. */
constexpr const char* kOnDemandOperators[] = {"EJA", "NJE", "LXJ", "XOJ", "JTL",
                                              "EJM", "VJT", "CNS", "TWY"};
constexpr int kHttpOk = 200;
constexpr int kHttpNotFound = 404;
constexpr int kHttpTooManyRequests = 429;

enum class State : uint8_t { kEmpty, kFound, kUnknown, kError };

/** A TLS session needs ~40 KB, with one contiguous ~17 KB block. Lookups are
 *  extras: skip them unless there's clear room, so the ADS-B fetch -- which
 *  shares the heap -- always gets its session. */
constexpr uint32_t kLookupMinFreeHeap = 50000;
constexpr uint32_t kLookupMinBlock = 24000;

bool enoughMemoryForLookup() {
#if defined(ESP_PLATFORM)
  return ESP.getFreeHeap() >= kLookupMinFreeHeap &&
         ESP.getMaxAllocHeap() >= kLookupMinBlock;
#else
  return true;  // host tests
#endif
}

/** Airport with its position to 0.01 degree (~1 km): plenty for checks
 *  against airports 80+ km away, at half the RAM of floats. */
constexpr int16_t kNoPos = INT16_MIN;

struct Airport {
  char code[5];
  int16_t lat_c;  // centidegrees, kNoPos if unknown
  int16_t lon_c;

  bool hasPos() const { return lat_c != kNoPos; }
  float lat() const { return lat_c / 100.0f; }
  float lon() const { return lon_c / 100.0f; }
};

struct Entry {
  char callsign[9];
  State state;
  /** Origin, [midpoint], destination. */
  uint8_t airport_count;
  Airport airports[3];
  /** Leg that fits the aircraft at the last check (start index), or -1. */
  int8_t shown_leg;
  unsigned long looked_up_ms;
  unsigned long last_seen_ms;
};

/** Where an aircraft was and how it was moving at the last fetch. */
struct Fix {
  float lat;
  float lon;
  float track_deg;
  float gs_knots;
};

struct Candidate {
  char callsign[9];
  Fix fix;
  float dist_km;
};

Entry s_cache[kCacheSize];
SemaphoreHandle_t s_mutex = nullptr;
bool s_backoff = false;
unsigned long s_backoff_until_ms = 0;

class Lock {
 public:
  Lock() {
    if (s_mutex != nullptr) {
      xSemaphoreTake(s_mutex, portMAX_DELAY);
    }
  }
  ~Lock() {
    if (s_mutex != nullptr) {
      xSemaphoreGive(s_mutex);
    }
  }
};

/** a - b in ms, signed, so millis() wrap-around compares correctly. */
long msSince(unsigned long now, unsigned long then) {
  return static_cast<long>(now - then);
}

Entry* findEntry(const char* callsign) {
  for (Entry& e : s_cache) {
    if (e.state != State::kEmpty && strcmp(e.callsign, callsign) == 0) {
      return &e;
    }
  }
  return nullptr;
}

/** A free slot, else the one whose aircraft was seen longest ago. */
Entry* allocEntry() {
  Entry* oldest = &s_cache[0];
  for (Entry& e : s_cache) {
    if (e.state == State::kEmpty) {
      return &e;
    }
    if (static_cast<long>(e.last_seen_ms - oldest->last_seen_ms) < 0) {
      oldest = &e;
    }
  }
  return oldest;
}

bool needsLookup(const Entry* e, unsigned long now) {
  if (e == nullptr) {
    return true;
  }
  if (e->state == State::kError) {
    return msSince(now, e->looked_up_ms) >= static_cast<long>(kRetryAfterErrorMs);
  }
  return msSince(now, e->looked_up_ms) >= static_cast<long>(kEntryMaxAgeMs);
}

bool isUpperAlpha(char c) { return c >= 'A' && c <= 'Z'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

/** IATA code if the airport has one, else ICAO; and its position. */
bool readAirport(JsonObjectConst json, Airport* out) {
  out->code[0] = '\0';
  out->lat_c = kNoPos;
  out->lon_c = kNoPos;
  if (json.isNull()) {
    return false;
  }
  const char* iata = json["iata_code"].as<const char*>();
  const char* icao = json["icao_code"].as<const char*>();
  const char* pick = nullptr;
  if (iata != nullptr && strlen(iata) == 3) {
    pick = iata;
  } else if (icao != nullptr && strlen(icao) >= 3 && strlen(icao) <= 4) {
    pick = icao;
  }
  if (pick == nullptr) {
    return false;
  }
  strncpy(out->code, pick, 4);
  out->code[4] = '\0';
  if (json["latitude"].is<float>() && json["longitude"].is<float>()) {
    out->lat_c = static_cast<int16_t>(lroundf(json["latitude"].as<float>() * 100.0f));
    out->lon_c = static_cast<int16_t>(lroundf(json["longitude"].as<float>() * 100.0f));
  }
  return true;
}

/** Ask adsbdb for one callsign; fills the entry's airports on kFound. */
State queryRoute(const Candidate& c, Entry* e, int* http_code) {
  char url[sizeof(kApiBase) + sizeof(c.callsign)];
  snprintf(url, sizeof(url), "%s%s", kApiBase, c.callsign);

  JsonDocument filter;
  JsonObject fr = filter["response"]["flightroute"].to<JsonObject>();
  for (const char* end : {"origin", "midpoint", "destination"}) {
    JsonObject a = fr[end].to<JsonObject>();
    a["iata_code"] = true;
    a["icao_code"] = true;
    a["latitude"] = true;
    a["longitude"] = true;
  }

  JsonDocument doc;
  const int code = http::getJson(url, filter, doc);
  *http_code = code;
  if (code == kHttpNotFound) {
    return State::kUnknown;  // {"response":"unknown callsign"}
  }
  if (code >= 400 && code < 500 && code != kHttpTooManyRequests) {
    return State::kUnknown;  // e.g. 400 for a callsign it won't parse: don't retry
  }
  if (code != kHttpOk) {
    return State::kError;
  }

  JsonObjectConst route = doc["response"]["flightroute"];
  Airport origin;
  Airport mid;
  Airport dest;
  if (!readAirport(route["origin"], &origin) ||
      !readAirport(route["destination"], &dest)) {
    return State::kUnknown;
  }
  e->airport_count = 0;
  e->airports[e->airport_count++] = origin;
  if (readAirport(route["midpoint"], &mid)) {
    e->airports[e->airport_count++] = mid;
  }
  e->airports[e->airport_count++] = dest;
  return State::kFound;
}

/** Leg a->b fits the aircraft: on the way between them, not flying away
 *  from b, and not flying back to a. Checks needing coordinates the database
 *  lacks are skipped. */
bool legFits(const Fix& f, const Airport& a, const Airport& b) {
  if (a.hasPos() && b.hasPos() &&
      !isPlausible(f.lat, f.lon, a.lat(), a.lon(), b.lat(), b.lon())) {
    return false;
  }
  if (b.hasPos() && !headingConsistent(f.lat, f.lon, f.track_deg, f.gs_knots,
                                       b.lat(), b.lon())) {
    return false;
  }
  return !(a.hasPos() && b.hasPos()) ||
         !headedBackToOrigin(f.lat, f.lon, f.track_deg, f.gs_knots, a.lat(),
                             a.lon(), b.lat(), b.lon());
}

/** Pick the leg (if any) that fits the aircraft right now. */
void evaluate(Entry* e, const Fix& f) {
  e->shown_leg = -1;
  if (e->state != State::kFound) {
    return;
  }
  for (int leg = 0; leg + 1 < e->airport_count; ++leg) {
    if (legFits(f, e->airports[leg], e->airports[leg + 1])) {
      e->shown_leg = static_cast<int8_t>(leg);
      return;
    }
  }
}

Fix fixOf(const adsb::Aircraft& p) {
  return Fix{p.lat, p.lon, p.track_deg, p.gs_knots};
}

void insertCandidate(Candidate* list, size_t* count, size_t cap,
                     const Candidate& c) {
  for (size_t i = 0; i < *count; ++i) {
    if (strcmp(list[i].callsign, c.callsign) == 0) {
      return;  // same flight listed twice by the feed
    }
  }
  size_t pos = *count;
  while (pos > 0 && list[pos - 1].dist_km > c.dist_km) {
    --pos;
  }
  if (pos >= cap) {
    return;
  }
  const size_t last = (*count < cap) ? *count : cap - 1;
  for (size_t i = last; i > pos; --i) {
    list[i] = list[i - 1];
  }
  list[pos] = c;
  if (*count < cap) {
    ++*count;
  }
}

const char* stateName(State s) {
  switch (s) {
    case State::kFound:
      return "found";
    case State::kUnknown:
      return "unknown";
    case State::kError:
      return "error";
    default:
      return "?";
  }
}

}  // namespace

void init() {
  if (s_mutex == nullptr) {
    s_mutex = xSemaphoreCreateMutex();
  }
}

bool isRoutableCallsign(const char* cs) {
  if (cs == nullptr) {
    return false;
  }
  if (!isUpperAlpha(cs[0]) || !isUpperAlpha(cs[1]) || !isUpperAlpha(cs[2]) ||
      !isDigit(cs[3])) {
    return false;
  }
  size_t n = 4;
  for (; cs[n] != '\0'; ++n) {
    if (n >= 8 || !(isUpperAlpha(cs[n]) || isDigit(cs[n]))) {
      return false;
    }
  }
  for (const char* op : kOnDemandOperators) {
    if (strncmp(cs, op, 3) == 0) {
      return false;
    }
  }
  return true;
}

float bearingDeg(float lat1, float lon1, float lat2, float lon2) {
  constexpr float kDegToRad = 0.01745329252f;
  const float p1 = lat1 * kDegToRad;
  const float p2 = lat2 * kDegToRad;
  const float dl = (lon2 - lon1) * kDegToRad;
  const float y = sinf(dl) * cosf(p2);
  const float x = cosf(p1) * sinf(p2) - sinf(p1) * cosf(p2) * cosf(dl);
  float b = atan2f(y, x) / kDegToRad;
  if (b < 0.0f) {
    b += 360.0f;
  }
  return b;
}

namespace {
float angleBetween(float a, float b) {
  float diff = fmodf(fabsf(a - b), 360.0f);
  return diff > 180.0f ? 360.0f - diff : diff;
}
}  // namespace

bool headedBackToOrigin(float lat, float lon, float track_deg, float gs_knots,
                        float origin_lat, float origin_lon, float dest_lat,
                        float dest_lon) {
  if (gs_knots < kHeadingCheckMinKnots ||
      distanceKm(lat, lon, dest_lat, dest_lon) < kOriginCheckMinFromDestKm ||
      distanceKm(lat, lon, origin_lat, origin_lon) < kOriginCheckMinKm) {
    return false;
  }
  return angleBetween(track_deg, bearingDeg(lat, lon, origin_lat, origin_lon)) <
         kTowardOriginDeg;
}

bool headingConsistent(float lat, float lon, float track_deg, float gs_knots,
                       float dest_lat, float dest_lon) {
  if (gs_knots < kHeadingCheckMinKnots ||
      distanceKm(lat, lon, dest_lat, dest_lon) < kHeadingCheckMinKm) {
    return true;
  }
  return angleBetween(track_deg, bearingDeg(lat, lon, dest_lat, dest_lon)) <=
         kHeadingToleranceDeg;
}

float distanceKm(float lat1, float lon1, float lat2, float lon2) {
  constexpr float kDegToRad = 0.01745329252f;
  constexpr float kEarthRadiusKm = 6371.0f;
  const float p1 = lat1 * kDegToRad;
  const float p2 = lat2 * kDegToRad;
  const float dp = (lat2 - lat1) * kDegToRad;
  const float dl = (lon2 - lon1) * kDegToRad;
  const float a = sinf(dp / 2) * sinf(dp / 2) +
                  cosf(p1) * cosf(p2) * sinf(dl / 2) * sinf(dl / 2);
  return 2.0f * kEarthRadiusKm * atan2f(sqrtf(a), sqrtf(1.0f - a));
}

bool isPlausible(float lat, float lon, float origin_lat, float origin_lon,
                 float dest_lat, float dest_lon) {
  const float direct = distanceKm(origin_lat, origin_lon, dest_lat, dest_lon);
  const float via = distanceKm(origin_lat, origin_lon, lat, lon) +
                    distanceKm(lat, lon, dest_lat, dest_lon);
  return via <= direct * kPlausibleDetourFactor + kPlausibleSlackKm;
}

void lookupPending(const adsb::Aircraft* planes, size_t count,
                   double center_lat, double center_lon, size_t max_lookups,
                   unsigned long deadline_ms) {
  if (max_lookups > kMaxCandidates) {
    max_lookups = kMaxCandidates;
  }
  const unsigned long now = millis();
  // During a pause no requests go out, but cached routes are still re-checked
  // against where each aircraft is now (below).
  bool paused = false;
  if (s_backoff) {
    if (msSince(now, s_backoff_until_ms) < 0) {
      paused = true;
    } else {
      s_backoff = false;
    }
  }

  Candidate cands[kMaxCandidates];
  size_t n_cands = 0;
  {
    const Lock lock;
    for (size_t i = 0; i < count; ++i) {
      const adsb::Aircraft& p = planes[i];
      if (!isRoutableCallsign(p.callsign)) {
        continue;
      }
      Entry* e = findEntry(p.callsign);
      if (e != nullptr) {
        e->last_seen_ms = now;
        evaluate(e, fixOf(p));  // re-check against where it is now
      }
      if (paused || !needsLookup(e, now)) {
        continue;
      }
      Candidate c;
      strncpy(c.callsign, p.callsign, sizeof(c.callsign));
      c.callsign[sizeof(c.callsign) - 1] = '\0';
      c.fix = fixOf(p);
      c.dist_km = distanceKm(static_cast<float>(center_lat),
                             static_cast<float>(center_lon), p.lat, p.lon);
      insertCandidate(cands, &n_cands, max_lookups, c);
    }
  }

  for (size_t i = 0; i < n_cands; ++i) {
    if (msSince(millis(), deadline_ms) >= 0) {
      break;
    }
    if (!enoughMemoryForLookup()) {
#if defined(ESP_PLATFORM)
      Serial.printf("route: skipping lookups, low memory (free %u, largest block %u)\n",
                    static_cast<unsigned>(ESP.getFreeHeap()),
                    static_cast<unsigned>(ESP.getMaxAllocHeap()));
#endif
      break;
    }
    // Fill a scratch entry outside the lock (the request takes a while).
    Entry result{};
    int code = 0;
    const State state = queryRoute(cands[i], &result, &code);

    const Lock lock;
    Entry* e = findEntry(cands[i].callsign);
    if (e == nullptr) {
      e = allocEntry();
      strncpy(e->callsign, cands[i].callsign, sizeof(e->callsign));
      e->callsign[sizeof(e->callsign) - 1] = '\0';
    }
    e->state = state;
    e->airport_count = state == State::kFound ? result.airport_count : 0;
    for (int k = 0; k < e->airport_count; ++k) {
      e->airports[k] = result.airports[k];
    }
    e->looked_up_ms = millis();
    e->last_seen_ms = e->looked_up_ms;
    evaluate(e, cands[i].fix);

    if (state == State::kFound) {
      Serial.printf("route: %s %s-%s%s%s, %s\n", e->callsign, e->airports[0].code,
                    e->airport_count == 3 ? e->airports[1].code : "",
                    e->airport_count == 3 ? "-" : "",
                    e->airports[e->airport_count - 1].code,
                    e->shown_leg >= 0 ? "fits" : "doesn't fit here, hidden");
    } else {
      Serial.printf("route: %s %s (%d)\n", e->callsign, stateName(state), code);
    }
    if (code == kHttpTooManyRequests) {
      s_backoff = true;
      s_backoff_until_ms = millis() + kBackoffAfterRateLimitMs;
      Serial.println("route: rate limited, pausing lookups for 5 min");
      break;
    }
    if (state == State::kError) {
      s_backoff = true;
      s_backoff_until_ms = millis() + kBackoffAfterErrorMs;
      Serial.println("route: lookup failed, pausing lookups for 1 min");
      break;
    }
  }
}

bool find(const char* callsign, Route* out) {
  if (!isRoutableCallsign(callsign)) {
    return false;
  }
  const Lock lock;
  const Entry* e = findEntry(callsign);
  if (e == nullptr || e->state != State::kFound || e->shown_leg < 0) {
    return false;
  }
  memcpy(out->from, e->airports[e->shown_leg].code, sizeof(out->from));
  memcpy(out->to, e->airports[e->shown_leg + 1].code, sizeof(out->to));
  return true;
}

}  // namespace services::routes
