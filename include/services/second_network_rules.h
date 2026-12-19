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

/** What the boot scan found for one network. rssi (dBm) only counts when seen. */
struct NetScan {
  Seen seen;
  int rssi;
};

/** Below this, home is treated as "barely there" (say, from the driveway). */
constexpr int kWeakRssiDbm = -75;

struct Attempt {
  Network network;
  uint8_t tries;
};

constexpr size_t kMaxAttempts = 8;

/** True if home should be tried before the second network: home wins unless
 *  the scan says it's missing or weak and the second network is a better bet. */
bool homeFirst(NetScan home, NetScan second);

/** Networks to try at boot, in order.
 *  - One network: a single entry with full_tries (unchanged behaviour).
 *  - Two networks: `rounds` rounds of one try each, alternating, starting with
 *    homeFirst()'s pick, so a network that won't take the radar (out of range,
 *    blocked, wrong password) only holds things up for one try at a time.
 *  Returns how many entries were written (at most out_cap). */
size_t planAttempts(bool has_home, bool has_second, NetScan home, NetScan second,
                    uint8_t full_tries, uint8_t rounds, Attempt* out, size_t out_cap);

/** Escapes & < > ' " for an HTML attribute. Returns false (and writes an empty
 *  string) if the result doesn't fit in out_size bytes. */
bool htmlEscape(const char* in, char* out, size_t out_size);

}  // namespace services::second_network
