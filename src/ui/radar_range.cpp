#include "ui/radar_range.h"

#include "ui/radar_theme.h"

#include <Preferences.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ui::radar {

namespace {

constexpr char kPrefsNamespace[] = "planeradar";
constexpr char kPrefsRangeKey[] = "rangeIdx";
constexpr char kPrefsMilesKey[] = "useMiles";
constexpr char kPrefsRunwaysKey[] = "showRwys";
constexpr char kPrefsAltColorsKey[] = "altColors";

struct OptionPref {
  const char* key;
  const char* name;
  bool default_on;
  bool value;
};

// Indexed by Option.
OptionPref s_options[] = {
    {"trails", "Trails", true, true},
    {"infoCard", "Flight card", true, true},
    {"routes", "Route lookup", true, true},
    {"sweep", "Radar sweep", true, true},
};
static_assert(sizeof(s_options) / sizeof(s_options[0]) ==
                  static_cast<size_t>(Option::kCount),
              "one OptionPref per Option");
constexpr uint8_t kDefaultRangeIndex = 1;  // 10 km ring
constexpr float kKmPerMile = 1.609344f;

Preferences s_prefs;
uint8_t s_range_index = kDefaultRangeIndex;
bool s_use_miles = false;
bool s_show_runways = true;
bool s_altitude_colors = true;

void saveRangeIndex() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putUChar(kPrefsRangeKey, s_range_index);
  s_prefs.end();
}

void saveUseMiles() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putBool(kPrefsMilesKey, s_use_miles);
  s_prefs.end();
}

void saveShowRunways() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putBool(kPrefsRunwaysKey, s_show_runways);
  s_prefs.end();
}

void saveAltitudeColors() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putBool(kPrefsAltColorsKey, s_altitude_colors);
  s_prefs.end();
}

bool portalCheckboxChecked(const char* value) {
  if (value == nullptr || value[0] == '\0') {
    return false;
  }
  // WiFiManager checkbox submits its value= attribute ("T", or "F" if we prefilled F).
  if ((value[0] == 'T' || value[0] == 't' || value[0] == 'F' || value[0] == 'f') &&
      value[1] == '\0') {
    return true;
  }
  return strcmp(value, "on") == 0;
}

}  // namespace

void rangeInit() {
  if (!s_prefs.begin(kPrefsNamespace, true)) {
    return;
  }
  const uint8_t saved = s_prefs.getUChar(kPrefsRangeKey, kDefaultRangeIndex);
  s_range_index =
      (saved < kRangePresetCount) ? saved : kDefaultRangeIndex;
  s_use_miles = s_prefs.getBool(kPrefsMilesKey, false);
  s_show_runways = s_prefs.getBool(kPrefsRunwaysKey, true);
  s_altitude_colors = s_prefs.getBool(kPrefsAltColorsKey, true);
  for (OptionPref& o : s_options) {
    o.value = s_prefs.getBool(o.key, o.default_on);
  }
  s_prefs.end();
}

void rangeNext() {
  s_range_index = static_cast<uint8_t>((s_range_index + 1) % kRangePresetCount);
  saveRangeIndex();
}

bool rangeStep(int delta) {
  int next = static_cast<int>(s_range_index) + delta;
  if (next < 0) {
    next = 0;
  }
  if (next >= static_cast<int>(kRangePresetCount)) {
    next = static_cast<int>(kRangePresetCount) - 1;
  }
  if (next == static_cast<int>(s_range_index)) {
    return false;
  }
  s_range_index = static_cast<uint8_t>(next);
  saveRangeIndex();
  return true;
}

const RangePreset& rangeCurrent() { return kRangePresets[s_range_index]; }

uint8_t rangeIndex() { return s_range_index; }

float fetchRadiusKm() {
  const float outer_km = rangeCurrent().outer_km;
  const float screen_r_px =
      static_cast<float>(kCenterX - kBeyondRingScreenMarginPx);
  return outer_km * (screen_r_px / static_cast<float>(kGridOuterRadius));
}

bool useMiles() { return s_use_miles; }

bool showRunways() { return s_show_runways; }

bool useAltitudeColors() { return s_altitude_colors; }

int rangeCurrentRing3Km() {
  return static_cast<int>(lroundf(rangeCurrent().ring3_km));
}

bool saveRangeFromPortalKm(const char* km_text) {
  if (km_text == nullptr || km_text[0] == '\0') {
    return false;
  }
  char* end = nullptr;
  const long km = strtol(km_text, &end, 10);
  if (end == km_text || *end != '\0') {
    return false;
  }
  for (size_t i = 0; i < kRangePresetCount; ++i) {
    if (lroundf(kRangePresets[i].ring3_km) == km) {
      if (i == s_range_index) {
        return false;
      }
      s_range_index = static_cast<uint8_t>(i);
      saveRangeIndex();
      Serial.printf("Range (portal): %ld km ring\n", km);
      return true;
    }
  }
  return false;
}

void saveAltitudeColorsFromPortal(const char* checkbox_value) {
  s_altitude_colors = portalCheckboxChecked(checkbox_value);
  saveAltitudeColors();
  Serial.printf("Altitude colors: %s\n", s_altitude_colors ? "on" : "off");
}

void saveMilesFromPortal(const char* checkbox_value) {
  s_use_miles = portalCheckboxChecked(checkbox_value);
  saveUseMiles();
  Serial.printf("Distance units: %s\n", s_use_miles ? "miles" : "km");
}

void saveRunwaysFromPortal(const char* checkbox_value) {
  s_show_runways = portalCheckboxChecked(checkbox_value);
  saveShowRunways();
  Serial.printf("Runway overlay: %s\n", s_show_runways ? "on" : "off");
}

bool option(Option which) {
  return s_options[static_cast<size_t>(which)].value;
}

void saveOptionFromPortal(Option which, const char* checkbox_value) {
  OptionPref& o = s_options[static_cast<size_t>(which)];
  o.value = portalCheckboxChecked(checkbox_value);
  if (s_prefs.begin(kPrefsNamespace, false)) {
    s_prefs.putBool(o.key, o.value);
    s_prefs.end();
  }
  Serial.printf("%s: %s\n", o.name, o.value ? "on" : "off");
}

void formatRing3Label(char* buf, size_t len, float ring3_km, bool use_miles) {
  if (use_miles) {
    const int mi = static_cast<int>(lroundf(ring3_km / kKmPerMile));
    snprintf(buf, len, "%dmi", mi);
  } else {
    const int km = static_cast<int>(lroundf(ring3_km));
    snprintf(buf, len, "%dkm", km);
  }
}

void formatCurrentRing3Label(char* buf, size_t len) {
  formatRing3Label(buf, len, rangeCurrent().ring3_km, s_use_miles);
}

void unitsReset() {
  s_use_miles = false;
  s_show_runways = true;
  s_altitude_colors = true;
  for (OptionPref& o : s_options) {
    o.value = o.default_on;
  }
  if (s_prefs.begin(kPrefsNamespace, false)) {
    s_prefs.remove(kPrefsMilesKey);
    s_prefs.remove(kPrefsRunwaysKey);
    s_prefs.remove(kPrefsAltColorsKey);
    for (const OptionPref& o : s_options) {
      s_prefs.remove(o.key);
    }
    s_prefs.end();
  }
}

}  // namespace ui::radar
