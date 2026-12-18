#include "services/second_network.h"

#include <Arduino.h>
#include <Preferences.h>

#include <cstring>

#include "services/radar_location.h"

namespace services::second_network {

namespace {

constexpr char kPrefsNamespace[] = "wifi2";
constexpr char kKeySsid[] = "ssid";
constexpr char kKeyPass[] = "pass";
constexpr char kKeyHasLoc[] = "hasloc";
constexpr char kKeyLat[] = "lat";
constexpr char kKeyLon[] = "lon";

Profile s_profile = {};

void persist(const Profile& p) {
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  if (p.ssid[0] == '\0') {
    prefs.clear();
  } else {
    prefs.putString(kKeySsid, p.ssid);
    prefs.putString(kKeyPass, p.pass);
    prefs.putBool(kKeyHasLoc, p.has_location);
    prefs.putDouble(kKeyLat, p.lat);
    prefs.putDouble(kKeyLon, p.lon);
  }
  prefs.end();
}

}  // namespace

void load() {
  s_profile = {};
  Preferences prefs;
  // Read-write so a missing namespace is created instead of logging an error.
  if (!prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  if (prefs.isKey(kKeySsid)) {
    prefs.getString(kKeySsid, s_profile.ssid, sizeof(s_profile.ssid));
    prefs.getString(kKeyPass, s_profile.pass, sizeof(s_profile.pass));
    s_profile.has_location = prefs.getBool(kKeyHasLoc, false);
    s_profile.lat = prefs.getDouble(kKeyLat, 0.0);
    s_profile.lon = prefs.getDouble(kKeyLon, 0.0);
  }
  prefs.end();
}

const Profile& profile() { return s_profile; }

bool configured() { return s_profile.ssid[0] != '\0'; }

ApplyResult saveFromPortal(const char* ssid, const char* pass, const char* loc) {
  Profile next = {};
  const ApplyResult r =
      applyFields(s_profile, ssid, pass, loc, services::location::parseLatLonText, &next);
  if (r.rejected) {
    Serial.println("Second network: name or password not valid, keeping the old one");
    return r;
  }
  if (r.location_rejected) {
    Serial.println("Second network: location not valid, keeping the old one");
  }
  if (r.changed) {
    s_profile = next;
    persist(s_profile);
    if (r.cleared) {
      Serial.println("Second network removed");
    } else if (s_profile.has_location) {
      Serial.printf("Second network saved: %s, location %.6f, %.6f\n", s_profile.ssid,
                    s_profile.lat, s_profile.lon);
    } else {
      Serial.printf("Second network saved: %s (uses the home location)\n",
                    s_profile.ssid);
    }
  }
  return r;
}

void clear() {
  s_profile = {};
  persist(s_profile);
}

}  // namespace services::second_network
