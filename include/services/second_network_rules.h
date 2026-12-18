#pragma once

// Rules for the optional second Wi-Fi network (say, a phone hotspot at the
// field). No Arduino dependencies, so they can be tested on a PC.

#include <cstddef>
#include <cstdint>

namespace services::second_network {

constexpr size_t kMaxSsidLen = 32;
constexpr size_t kMaxPassLen = 64;
constexpr size_t kMinPassLen = 8;  // WPA/WPA2; an empty password means an open network

struct Profile {
  char ssid[kMaxSsidLen + 1];
  char pass[kMaxPassLen + 1];
  bool has_location;  // false: the radar keeps the home location on this network
  double lat;
  double lon;
};

/** Parses "lat, lon" the way the home location box does. */
using LatLonParser = bool (*)(const char* text, double* lat, double* lon);

struct ApplyResult {
  bool changed;            // *out differs from old
  bool cleared;            // name was blank, so the second network is removed
  bool rejected;           // name or password invalid; *out is old, unchanged
  bool location_rejected;  // location text didn't parse; previous location kept
};

/** Applies the setup-page fields to the stored profile.
 *  - Blank name: second network removed.
 *  - Blank password with the same name: the saved password is kept.
 *    Blank password with a new name: open network.
 *  - Blank location: the radar keeps the home location on this network.
 *  - A location that doesn't parse keeps the previous one.
 *  The name is trimmed of leading/trailing spaces; the password is not. */
ApplyResult applyFields(const Profile& old, const char* ssid_in, const char* pass_in,
                        const char* loc_in, LatLonParser parse, Profile* out);

enum class Network : uint8_t { kHome, kSecond };
enum class Seen : int8_t { kUnknown = -1, kNo = 0, kYes = 1 };

struct Attempt {
  Network network;
  uint8_t tries;
};

/** Order of networks to try at boot. Networks seen in the scan go first, then
 *  ones not checked, then ones not seen; home wins ties. A network that wasn't
 *  seen still gets one try (a phone hotspot may not answer scans).
 *  Returns how many entries were written to out (0 to 2). */
size_t planAttempts(bool has_home, bool has_second, Seen home_seen, Seen second_seen,
                    uint8_t full_tries, Attempt out[2]);

/** Escapes & < > ' " for an HTML attribute. Returns false (and writes an empty
 *  string) if the result doesn't fit in out_size bytes. */
bool htmlEscape(const char* in, char* out, size_t out_size);

}  // namespace services::second_network
