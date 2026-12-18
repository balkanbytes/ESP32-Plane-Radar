#include "services/radar_location.h"

#include <Preferences.h>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "config.h"

namespace services::location {

namespace {

constexpr char kPrefsNamespace[] = "radar";
constexpr char kKeyLat[] = "lat";
constexpr char kKeyLon[] = "lon";

// Home location (saved). While the radar is on the second Wi-Fi network and
// that network has its own location, the alternate center is used instead.
double s_lat = config::kDefaultRadarLat;
double s_lon = config::kDefaultRadarLon;
bool s_alt_active = false;
double s_alt_lat = 0.0;
double s_alt_lon = 0.0;

bool parseCoord(const char* text, double* out) {
  if (text == nullptr || text[0] == '\0') {
    return false;
  }
  char* end = nullptr;
  const double v = strtod(text, &end);
  if (end == text || (end != nullptr && *end != '\0')) {
    return false;
  }
  *out = v;
  return true;
}

bool validLatLon(double lat, double lon) {
  return lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0;
}

void persist(double lat, double lon) {
  Preferences prefs;
  prefs.begin(kPrefsNamespace, false);
  prefs.putDouble(kKeyLat, lat);
  prefs.putDouble(kKeyLon, lon);
  prefs.end();
  s_lat = lat;
  s_lon = lon;
}

}  // namespace

void init() {
  s_alt_active = false;
  Preferences prefs;
  prefs.begin(kPrefsNamespace, true);
  if (prefs.isKey(kKeyLat) && prefs.isKey(kKeyLon)) {
    const double lat = prefs.getDouble(kKeyLat, config::kDefaultRadarLat);
    const double lon = prefs.getDouble(kKeyLon, config::kDefaultRadarLon);
    if (validLatLon(lat, lon)) {
      s_lat = lat;
      s_lon = lon;
    }
  }
  prefs.end();
}

double lat() { return s_alt_active ? s_alt_lat : s_lat; }

double lon() { return s_alt_active ? s_alt_lon : s_lon; }

double homeLat() { return s_lat; }

double homeLon() { return s_lon; }

void useAlternate(double lat, double lon) {
  if (!validLatLon(lat, lon)) {
    s_alt_active = false;
    return;
  }
  s_alt_lat = lat;
  s_alt_lon = lon;
  s_alt_active = true;
}

void useHome() { s_alt_active = false; }

bool usingAlternate() { return s_alt_active; }

bool saveFromStrings(const char* lat_str, const char* lon_str) {
  double lat = 0.0;
  double lon = 0.0;
  if (!parseCoord(lat_str, &lat) || !parseCoord(lon_str, &lon)) {
    return false;
  }
  if (!validLatLon(lat, lon)) {
    return false;
  }
  persist(lat, lon);
  Serial.printf("Radar location saved: %.6f, %.6f\n", lat, lon);
  return true;
}

namespace {

/** Skip spaces, tabs and degree signs (UTF-8 C2 B0, or a bare 0xB0). */
const char* skipFiller(const char* p) {
  for (;;) {
    if (*p == ' ' || *p == '\t') {
      ++p;
    } else if (static_cast<unsigned char>(p[0]) == 0xC2 &&
               static_cast<unsigned char>(p[1]) == 0xB0) {
      p += 2;
    } else if (static_cast<unsigned char>(*p) == 0xB0) {
      ++p;
    } else {
      return p;
    }
  }
}

/** One coordinate: a number, optionally followed by N/S/E/W. */
bool parseOne(const char** cursor, double* value, char* hemisphere) {
  const char* p = skipFiller(*cursor);
  char* end = nullptr;
  const double v = strtod(p, &end);
  if (end == p) {
    return false;
  }
  // Plain decimal only: strtod also takes "nan", "inf" and hex ("0x2A").
  for (const char* q = p; q < end; ++q) {
    if (!((*q >= '0' && *q <= '9') || *q == '.' || *q == '-' || *q == '+' ||
          *q == 'e' || *q == 'E')) {
      return false;
    }
  }
  p = skipFiller(end);
  *hemisphere = '\0';
  const char h = static_cast<char>(*p & ~0x20);  // upper-case ASCII letters
  if (h == 'N' || h == 'S' || h == 'E' || h == 'W') {
    *hemisphere = h;
    ++p;
  }
  *value = v;
  *cursor = p;
  return true;
}

double applyHemisphere(double v, char h) {
  if (h == 'S' || h == 'W') {
    return -fabs(v);
  }
  if (h == 'N' || h == 'E') {
    return fabs(v);
  }
  return v;
}

}  // namespace

bool parseLatLonText(const char* text, double* lat_out, double* lon_out) {
  if (text == nullptr) {
    return false;
  }
  const char* p = text;
  double a = 0.0;
  double b = 0.0;
  char ha = '\0';
  char hb = '\0';
  if (!parseOne(&p, &a, &ha)) {
    return false;
  }
  p = skipFiller(p);
  if (*p == ',' || *p == ';' || *p == '/') {
    ++p;
  }
  if (!parseOne(&p, &b, &hb)) {
    return false;
  }
  p = skipFiller(p);
  if (*p != '\0') {
    return false;
  }
  // "71.19° W, 42.50° N": letters say the order is lon, lat.
  if ((ha == 'E' || ha == 'W') && (hb == 'N' || hb == 'S' || hb == '\0')) {
    const double t = a;
    a = b;
    b = t;
    const char th = ha;
    ha = hb;
    hb = th;
  }
  // Latitude takes N/S, longitude E/W; "42.5 W" or "71.2 N" is a typo.
  if ((ha != '\0' && ha != 'N' && ha != 'S') ||
      (hb != '\0' && hb != 'E' && hb != 'W')) {
    return false;
  }
  // A minus sign with N or E contradicts the letter ("-42.5 N").
  if ((a < 0.0 && ha == 'N') || (b < 0.0 && hb == 'E')) {
    return false;
  }
  const double lat = applyHemisphere(a, ha);
  const double lon = applyHemisphere(b, hb);
  if (!validLatLon(lat, lon)) {
    return false;
  }
  *lat_out = lat;
  *lon_out = lon;
  return true;
}

bool saveFromText(const char* text) {
  double lat = 0.0;
  double lon = 0.0;
  if (!parseLatLonText(text, &lat, &lon)) {
    return false;
  }
  persist(lat, lon);
  Serial.printf("Radar location saved: %.6f, %.6f\n", lat, lon);
  return true;
}

void clear() {
  Preferences prefs;
  prefs.begin(kPrefsNamespace, false);
  prefs.remove(kKeyLat);
  prefs.remove(kKeyLon);
  prefs.end();
  s_lat = config::kDefaultRadarLat;
  s_lon = config::kDefaultRadarLon;
  s_alt_active = false;
}

}  // namespace services::location
