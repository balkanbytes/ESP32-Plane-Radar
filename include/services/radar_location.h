#pragma once

namespace services::location {

/** Load saved lat/lon from NVS, or use config defaults. Call once before WiFi setup. */
void init();

/** Center the radar uses right now: the home location, or the second Wi-Fi
 *  network's location while the radar is on that network (see useAlternate). */
double lat();
double lon();

/** The saved home location (config defaults when nothing is stored). */
double homeLat();
double homeLon();

/** Center on another spot without changing the saved home location. */
void useAlternate(double lat, double lon);
/** Back to the home location. */
void useHome();
bool usingAlternate();

/** Parse portal strings, validate, persist to NVS as the home location. */
bool saveFromStrings(const char* lat_str, const char* lon_str);

/** Parse one "lat, lon" string as copied from a map app and validate it.
 *  Accepts "42.50480, -71.19560", "42.5048 -71.1956", and hemisphere forms
 *  like "42.5048° N, 71.1956° W" (either order when letters are given). */
bool parseLatLonText(const char* text, double* lat_out, double* lon_out);

/** parseLatLonText, then persist to NVS as the home location. */
bool saveFromText(const char* text);

/** Clear stored coordinates (e.g. with WiFi credential reset). */
void clear();

}  // namespace services::location
