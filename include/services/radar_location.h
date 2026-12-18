#pragma once

namespace services::location {

/** Load saved lat/lon from NVS, or use config defaults. Call once before WiFi setup. */
void init();

/** Factory defaults when nothing is stored (also used for portal field prefill). */
double lat();
double lon();

/** Parse portal strings, validate, persist to NVS, update runtime values. */
bool saveFromStrings(const char* lat_str, const char* lon_str);

/** Parse one "lat, lon" string as copied from a map app and validate it.
 *  Accepts "42.50480, -71.19560", "42.5048 -71.1956", and hemisphere forms
 *  like "42.5048° N, 71.1956° W" (either order when letters are given). */
bool parseLatLonText(const char* text, double* lat_out, double* lon_out);

/** parseLatLonText, then persist to NVS and update runtime values. */
bool saveFromText(const char* text);

/** Clear stored coordinates (e.g. with WiFi credential reset). */
void clear();

}  // namespace services::location
