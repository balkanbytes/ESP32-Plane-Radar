#include "services/adsb_client.h"

#include <HTTPClient.h>  // HTTP_CODE_OK

#include <ArduinoJson.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <cstring>

#include "config.h"
#include "services/https_json.h"

namespace services::adsb {

namespace {

constexpr char kApiBase[] = "https://opendata.adsb.fi/api/v3/lat/";
constexpr float kKmPerNm = 1.852f;

Aircraft s_aircraft[kMaxAircraft];
size_t s_aircraft_count = 0;
unsigned long s_last_update_ms = 0;
SemaphoreHandle_t s_mutex = nullptr;
volatile int s_last_status = 0;
volatile unsigned s_last_free_heap = 0;

/** Publish parsed aircraft to the shared buffer atomically. */
void publish(const Aircraft* src, size_t count) {
  if (s_mutex != nullptr) {
    xSemaphoreTake(s_mutex, portMAX_DELAY);
  }
  for (size_t i = 0; i < count; ++i) {
    s_aircraft[i] = src[i];
  }
  s_aircraft_count = count;
  s_last_update_ms = millis();  // base time for dead-reckoning
  if (s_mutex != nullptr) {
    xSemaphoreGive(s_mutex);
  }
}


float kmToNauticalMiles(float km) { return km / kKmPerNm; }

bool readJsonFloat(const JsonObject& obj, const char* key, float* out) {
  if (obj[key].is<float>() || obj[key].is<double>() || obj[key].is<int>()) {
    *out = obj[key].as<float>();
    return true;
  }
  return false;
}

float pickNoseHeading(const JsonObject& plane) {
  float v = 0.0f;
  if (readJsonFloat(plane, "true_heading", &v)) {
    return v;
  }
  if (readJsonFloat(plane, "mag_heading", &v)) {
    return v;
  }
  if (readJsonFloat(plane, "track", &v)) {
    return v;
  }
  if (readJsonFloat(plane, "dir", &v)) {
    return v;
  }
  return 0.0f;
}

float pickTrackHeading(const JsonObject& plane) {
  float v = 0.0f;
  if (readJsonFloat(plane, "track", &v)) {
    return v;
  }
  if (readJsonFloat(plane, "true_heading", &v)) {
    return v;
  }
  if (readJsonFloat(plane, "mag_heading", &v)) {
    return v;
  }
  if (readJsonFloat(plane, "dir", &v)) {
    return v;
  }
  return 0.0f;
}

float pickGroundSpeed(const JsonObject& plane) {
  float v = 0.0f;
  if (readJsonFloat(plane, "gs", &v)) {
    return v;
  }
  if (readJsonFloat(plane, "tas", &v)) {
    return v;
  }
  if (readJsonFloat(plane, "ias", &v)) {
    return v;
  }
  return 0.0f;
}

bool isOnGround(const JsonObject& plane) {
  if (!plane["alt_baro"].is<const char*>()) {
    return false;
  }
  return strcmp(plane["alt_baro"].as<const char*>(), "ground") == 0;
}

void copyJsonStringTrimmed(const JsonObject& obj, const char* key, char* out,
                           size_t out_len) {
  out[0] = '\0';
  if (out_len == 0 || !obj[key].is<const char*>()) {
    return;
  }
  const char* s = obj[key].as<const char*>();
  size_t n = strnlen(s, out_len - 1);
  while (n > 0 && s[n - 1] == ' ') {
    --n;
  }
  memcpy(out, s, n);
  out[n] = '\0';
}

void formatAltitudeTag(const JsonObject& plane, char* out, size_t out_len) {
  out[0] = '\0';
  if (out_len == 0) {
    return;
  }

  if (plane["alt_baro"].is<const char*>()) {
    const char* s = plane["alt_baro"].as<const char*>();
    if (strcmp(s, "ground") == 0) {
      strncpy(out, "GND", out_len - 1);
      out[out_len - 1] = '\0';
      return;
    }
  }

  float alt = 0.0f;
  if (readJsonFloat(plane, "alt_baro", &alt) ||
      readJsonFloat(plane, "alt_geom", &alt)) {
    snprintf(out, out_len, "%d ft", static_cast<int>(lroundf(alt)));
  }
}

void fillTagFields(Aircraft* ac, const JsonObject& plane) {
  copyJsonStringTrimmed(plane, "flight", ac->callsign, sizeof(ac->callsign));
  if (ac->callsign[0] == '\0') {
    copyJsonStringTrimmed(plane, "hex", ac->callsign, sizeof(ac->callsign));
  }

  copyJsonStringTrimmed(plane, "t", ac->type, sizeof(ac->type));
  formatAltitudeTag(plane, ac->alt, sizeof(ac->alt));

  float alt = 0.0f;
  ac->alt_ft = (readJsonFloat(plane, "alt_baro", &alt) ||
                readJsonFloat(plane, "alt_geom", &alt))
                   ? static_cast<int32_t>(lroundf(alt))
                   : kAltitudeUnknown;

  float rate = 0.0f;
  if (readJsonFloat(plane, "baro_rate", &rate) ||
      readJsonFloat(plane, "geom_rate", &rate)) {
    if (rate > 32000.0f) rate = 32000.0f;
    if (rate < -32000.0f) rate = -32000.0f;
    ac->vert_rate_fpm = static_cast<int16_t>(lroundf(rate));
  } else {
    ac->vert_rate_fpm = kVertRateUnknown;
  }

  ac->icao = parseIcaoHex(plane["hex"].as<const char*>());
  ac->squawk = parseSquawk(plane["squawk"].as<const char*>());
  ac->category = packCategory(plane["category"].as<const char*>());

  ac->flags = 0;
  if (plane["dbFlags"].is<int>() && (plane["dbFlags"].as<int>() & 1) != 0) {
    ac->flags |= kFlagMilitary;
  }
  if (isEmergencySquawk(ac->squawk) ||
      isEmergencyStatus(plane["emergency"].as<const char*>())) {
    ac->flags |= kFlagEmergency;
  }
}

}  // namespace

uint8_t packCategory(const char* text) {
  if (text == nullptr || text[0] < 'A' || text[0] > 'D' || text[1] < '0' ||
      text[1] > '7' || text[2] != '\0') {
    return 0;
  }
  return static_cast<uint8_t>(((text[0] - 'A' + 1) << 4) | (text[1] - '0'));
}

uint16_t parseSquawk(const char* text) {
  if (text == nullptr) {
    return 0;
  }
  uint16_t v = 0;
  for (int i = 0; i < 4; ++i) {
    if (text[i] < '0' || text[i] > '7') {
      return 0;
    }
    v = static_cast<uint16_t>(v * 10 + (text[i] - '0'));
  }
  return text[4] == '\0' ? v : 0;
}

uint32_t parseIcaoHex(const char* text) {
  if (text == nullptr) {
    return 0;
  }
  uint32_t flag = 0;
  if (*text == '~') {
    flag = kIcaoNonIcaoBit;
    ++text;
  }
  uint32_t v = 0;
  int digits = 0;
  for (; *text != '\0'; ++text) {
    const char c = *text;
    int d = -1;
    if (c >= '0' && c <= '9') d = c - '0';
    else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
    if (d < 0 || ++digits > 6) {
      return 0;
    }
    v = (v << 4) | static_cast<uint32_t>(d);
  }
  return digits == 6 ? (v | flag) : 0;
}

bool isEmergencySquawk(uint16_t squawk) {
  return squawk == 7500 || squawk == 7600 || squawk == 7700;
}

bool isEmergencyStatus(const char* status) {
  if (status == nullptr || status[0] == '\0') {
    return false;
  }
  // "lifeguard" is a medical-priority flight, not distress; "none" is normal
  // and "reserved" is an unassigned code.
  return strcmp(status, "none") != 0 && strcmp(status, "lifeguard") != 0 &&
         strcmp(status, "reserved") != 0;
}

void init() {
  if (s_mutex == nullptr) {
    s_mutex = xSemaphoreCreateMutex();
  }
}

void setPollFn(PollFn fn) { services::http::setPollFn(fn); }

size_t aircraftCount() { return s_aircraft_count; }

const Aircraft* aircraftList() { return s_aircraft; }

unsigned long lastUpdateMs() { return s_last_update_ms; }

int lastFetchStatus() { return s_last_status; }

unsigned lastFetchFreeHeap() { return s_last_free_heap; }

size_t snapshotAircraft(Aircraft* out, size_t max_out,
                        unsigned long* out_last_update_ms) {
  if (s_mutex != nullptr) {
    xSemaphoreTake(s_mutex, portMAX_DELAY);
  }
  const size_t count =
      s_aircraft_count < max_out ? s_aircraft_count : max_out;
  for (size_t i = 0; i < count; ++i) {
    out[i] = s_aircraft[i];
  }
  if (out_last_update_ms != nullptr) {
    *out_last_update_ms = s_last_update_ms;
  }
  if (s_mutex != nullptr) {
    xSemaphoreGive(s_mutex);
  }
  return count;
}

namespace {

/** BodyStream with one byte of look-ahead, for walking the "ac" array. */
class PeekStream {
 public:
  explicit PeekStream(services::http::BodyStream& in) : in_(in) {}
  int read() {
    if (pushed_ >= 0) {
      const int c = pushed_;
      pushed_ = -1;
      return c;
    }
    return in_.read();
  }
  size_t readBytes(char* buf, size_t length) {
    size_t n = 0;
    while (n < length) {
      const int c = read();
      if (c < 0) {
        break;
      }
      buf[n++] = static_cast<char>(c);
    }
    return n;
  }
  int peek() {
    if (pushed_ < 0) {
      pushed_ = in_.read();
    }
    return pushed_;
  }
  void skipSpace() {
    while (peek() == ' ' || peek() == '\n' || peek() == '\r' || peek() == '\t') {
      read();
    }
  }
  /** Consume up to and including `pattern`; false if the body ends first. */
  bool skipPast(const char* pattern) {
    const size_t len = strlen(pattern);
    size_t matched = 0;
    while (matched < len) {
      const int c = read();
      if (c < 0) {
        return false;
      }
      if (c == pattern[matched]) {
        ++matched;
      } else {
        matched = (c == pattern[0]) ? 1 : 0;
      }
    }
    return true;
  }

 private:
  services::http::BodyStream& in_;
  int pushed_ = -1;
};

struct FetchCtx {
  Aircraft* out;
  size_t count;
};

/** Fill one Aircraft from one "ac" element; false if it isn't drawable. */
bool readAircraft(JsonObject plane, Aircraft* a) {
  if (!plane["lat"].is<float>() || !plane["lon"].is<float>()) {
    return false;
  }
  if (isOnGround(plane) && !config::kAdsbShowGroundAircraft) {
    return false;
  }
  a->lat = plane["lat"].as<float>();
  a->lon = plane["lon"].as<float>();
  a->nose_deg = pickNoseHeading(plane);
  a->track_deg = pickTrackHeading(plane);
  a->gs_knots = pickGroundSpeed(plane);

  // seen_pos: seconds since this position was measured. Use it as the
  // dead-reckoning age offset, capped so a very stale fix isn't flung far.
  float seen_pos = 0.0f;
  readJsonFloat(plane, "seen_pos", &seen_pos);
  if (seen_pos < 0.0f) seen_pos = 0.0f;
  if (seen_pos > 30.0f) seen_pos = 30.0f;
  a->pos_age_ms = static_cast<uint32_t>(seen_pos * 1000.0f);

  fillTagFields(a, plane);
  return true;
}

/**
 * Walk {"ac":[ {...}, {...} ], ...} one aircraft at a time, so only one
 * aircraft's JSON is in memory at once. Holding the whole response used up to
 * ~30 KB on a busy evening -- on top of the TLS session, which on the C3 is
 * what ran the heap out.
 */
bool parseAircraftStream(services::http::BodyStream& body, void* p) {
  auto* ctx = static_cast<FetchCtx*>(p);
  PeekStream in(body);
  if (!in.skipPast("\"ac\"")) {
    Serial.println("adsb: no \"ac\" list in response");
    return false;
  }
  in.skipSpace();
  if (in.read() != ':') {
    return false;
  }
  in.skipSpace();
  if (in.peek() == 'n') {
    return true;  // "ac": null -- nothing in range
  }
  if (in.read() != '[') {
    return false;
  }

  // Keep only the fields we render; the rest never reaches RAM.
  JsonDocument filter;
  for (const char* key :
       {"lat", "lon", "true_heading", "mag_heading", "track", "dir", "gs",
        "tas", "ias", "alt_baro", "alt_geom", "seen_pos", "flight", "hex", "t",
        "category", "squawk", "emergency", "dbFlags", "baro_rate",
        "geom_rate"}) {
    filter[key] = true;
  }

  JsonDocument doc;
  for (;;) {
    in.skipSpace();
    if (in.peek() == ']') {
      in.read();
      return true;
    }
    if (in.peek() != '{') {
      return false;
    }
    const DeserializationError err =
        deserializeJson(doc, in, DeserializationOption::Filter(filter));
    if (err) {
      Serial.printf("adsb: JSON parse error: %s\n", err.c_str());
      return false;
    }
    if (ctx->count < kMaxAircraft &&
        readAircraft(doc.as<JsonObject>(), &ctx->out[ctx->count])) {
      ++ctx->count;
    }
    in.skipSpace();
    const int sep = in.read();
    if (sep == ']') {
      return true;
    }
    if (sep != ',') {
      return false;
    }
  }
}

}  // namespace

bool fetchUpdate(double center_lat, double center_lon, float fetch_radius_km) {
  const float dist_nm = kmToNauticalMiles(fetch_radius_km);

  String url = kApiBase;
  url += String(center_lat, 6);
  url += "/lon/";
  url += String(center_lon, 6);
  url += "/dist/";
  url += String(dist_nm, 1);

  // Parse into a local buffer, then publish atomically so a reader on another
  // thread never sees a half-updated list. Static: this task is its only user,
  // and it would otherwise take 4 KB of the task's stack.
  static Aircraft parsed[kMaxAircraft];
  FetchCtx ctx{parsed, 0};
  const int code = services::http::getStream(url.c_str(), parseAircraftStream, &ctx);
  s_last_status = code;
  s_last_free_heap = ESP.getFreeHeap();
  if (code != HTTP_CODE_OK) {
    Serial.printf("adsb: fetch failed (%d), free heap %u, largest block %u\n", code,
                  s_last_free_heap, static_cast<unsigned>(ESP.getMaxAllocHeap()));
    return false;
  }

  publish(parsed, ctx.count);
  Serial.printf("adsb: %u aircraft, free heap %u (min %u, largest block %u), task stack left %u\n",
                static_cast<unsigned>(ctx.count), static_cast<unsigned>(ESP.getFreeHeap()),
                static_cast<unsigned>(ESP.getMinFreeHeap()),
                static_cast<unsigned>(ESP.getMaxAllocHeap()),
                static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
  return true;
}

}  // namespace services::adsb
