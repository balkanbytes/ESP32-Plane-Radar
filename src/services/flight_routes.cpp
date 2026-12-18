#include "services/flight_routes.h"

#include <Arduino.h>
#include <ArduinoJson.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "services/https_json.h"

namespace services::routes {

namespace {

constexpr char kApiBase[] = "https://api.adsbdb.com/v0/callsign/";
constexpr size_t kCacheSize = adsb::kMaxAircraft + 16;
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
constexpr int kHttpOk = 200;
constexpr int kHttpNotFound = 404;
constexpr int kHttpTooManyRequests = 429;

enum class State : uint8_t { kEmpty, kFound, kUnknown, kImplausible, kError };

struct Entry {
  char callsign[9];
  Route route;
  State state;
  unsigned long looked_up_ms;
  unsigned long last_seen_ms;
};

struct Candidate {
  char callsign[9];
  float lat;
  float lon;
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

/** IATA code if the airport has one, else ICAO. */
void copyAirportCode(JsonObjectConst airport, char* out) {
  out[0] = '\0';
  const char* iata = airport["iata_code"].as<const char*>();
  const char* icao = airport["icao_code"].as<const char*>();
  const char* pick = nullptr;
  if (iata != nullptr && strlen(iata) == 3) {
    pick = iata;
  } else if (icao != nullptr && strlen(icao) >= 3 && strlen(icao) <= 4) {
    pick = icao;
  }
  if (pick != nullptr) {
    strncpy(out, pick, 4);
    out[4] = '\0';
  }
}

bool airportLatLon(JsonObjectConst airport, float* lat, float* lon) {
  if (!airport["latitude"].is<float>() || !airport["longitude"].is<float>()) {
    return false;
  }
  *lat = airport["latitude"].as<float>();
  *lon = airport["longitude"].as<float>();
  return true;
}

/** Leg a->b is plausible for the aircraft, or the coordinates are missing. */
bool legPlausible(const Candidate& c, JsonObjectConst a, JsonObjectConst b) {
  float alat, alon, blat, blon;
  if (!airportLatLon(a, &alat, &alon) || !airportLatLon(b, &blat, &blon)) {
    return true;  // nothing to check against; trust the database
  }
  return isPlausible(c.lat, c.lon, alat, alon, blat, blon);
}

/**
 * Ask adsbdb for one callsign. Multi-stop routes (origin, midpoint,
 * destination) report whichever leg the aircraft is on.
 */
State queryRoute(const Candidate& c, Route* out, int* http_code) {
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
  JsonObjectConst origin = route["origin"];
  JsonObjectConst dest = route["destination"];
  JsonObjectConst mid = route["midpoint"];
  if (origin.isNull() || dest.isNull()) {
    return State::kUnknown;
  }

  JsonObjectConst from = origin;
  JsonObjectConst to = dest;
  if (!mid.isNull()) {
    if (legPlausible(c, origin, mid)) {
      to = mid;
    } else if (legPlausible(c, mid, dest)) {
      from = mid;
    } else {
      return State::kImplausible;
    }
  } else if (!legPlausible(c, origin, dest)) {
    return State::kImplausible;
  }

  copyAirportCode(from, out->from);
  copyAirportCode(to, out->to);
  if (out->from[0] == '\0' || out->to[0] == '\0') {
    return State::kUnknown;
  }
  return State::kFound;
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
    case State::kImplausible:
      return "implausible here";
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
  return true;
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
  if (max_lookups == 0) {
    return;
  }
  if (max_lookups > kMaxCandidates) {
    max_lookups = kMaxCandidates;
  }
  const unsigned long now = millis();
  if (s_backoff) {
    if (msSince(now, s_backoff_until_ms) < 0) {
      return;
    }
    s_backoff = false;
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
      }
      if (!needsLookup(e, now)) {
        continue;
      }
      Candidate c;
      strncpy(c.callsign, p.callsign, sizeof(c.callsign));
      c.callsign[sizeof(c.callsign) - 1] = '\0';
      c.lat = p.lat;
      c.lon = p.lon;
      c.dist_km = distanceKm(static_cast<float>(center_lat),
                             static_cast<float>(center_lon), p.lat, p.lon);
      insertCandidate(cands, &n_cands, max_lookups, c);
    }
  }

  for (size_t i = 0; i < n_cands; ++i) {
    if (msSince(millis(), deadline_ms) >= 0) {
      break;
    }
    Route route{};
    int code = 0;
    const State state = queryRoute(cands[i], &route, &code);

    const Lock lock;
    Entry* e = findEntry(cands[i].callsign);
    if (e == nullptr) {
      e = allocEntry();
      strncpy(e->callsign, cands[i].callsign, sizeof(e->callsign));
      e->callsign[sizeof(e->callsign) - 1] = '\0';
    }
    e->state = state;
    e->route = route;
    e->looked_up_ms = millis();
    e->last_seen_ms = e->looked_up_ms;

    if (state == State::kFound) {
      Serial.printf("route: %s %s-%s\n", e->callsign, route.from, route.to);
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
  if (e == nullptr || e->state != State::kFound) {
    return false;
  }
  *out = e->route;
  return true;
}

}  // namespace services::routes
