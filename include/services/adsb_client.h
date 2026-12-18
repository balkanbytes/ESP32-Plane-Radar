#pragma once

#include <climits>

#include <cstddef>
#include <cstdint>

namespace services::adsb {

struct Aircraft {
  float lat;
  float lon;
  float nose_deg;
  float track_deg;
  float gs_knots;
  /** Age of the position fix at fetch time (ms), from the feed's seen_pos.
   *  Added to the elapsed time when dead-reckoning so the drawn position
   *  reflects the estimated current location, not the already-stale fix. */
  uint32_t pos_age_ms;
  char callsign[9];
  char type[5];
  char alt[12];
  /** Barometric (else geometric) altitude in feet; kAltitudeUnknown if absent. */
  int32_t alt_ft;
  /** 24-bit ICAO address from "hex"; kIcaoNonIcaoBit set for "~" (TIS-B)
   *  addresses. 0 when absent. Stable per airframe: trails key on it. */
  uint32_t icao;
  /** Vertical rate in ft/min (baro_rate, else geom_rate); kVertRateUnknown if absent. */
  int16_t vert_rate_fpm;
  /** Transponder code as its four octal digits read as decimal (7700); 0 if absent. */
  uint16_t squawk;
  /** Emitter category packed as (letter - 'A' + 1) << 4 | digit: A1 = 0x11,
   *  A5 = 0x15, A7 = 0x17. 0 when absent. */
  uint8_t category;
  /** kFlagMilitary | kFlagEmergency. */
  uint8_t flags;
};

constexpr int32_t kAltitudeUnknown = INT32_MIN;
constexpr int16_t kVertRateUnknown = INT16_MIN;
constexpr uint32_t kIcaoNonIcaoBit = 1u << 24;

constexpr uint8_t kFlagMilitary = 1 << 0;
/** Squawk 7500/7600/7700, or an ADS-B emergency status other than lifeguard. */
constexpr uint8_t kFlagEmergency = 1 << 1;

constexpr uint8_t kCategoryLight = 0x11;      // A1: < 15,500 lb
constexpr uint8_t kCategorySmall = 0x12;      // A2: 15,500 - 75,000 lb
constexpr uint8_t kCategoryHeavy = 0x15;      // A5: > 300,000 lb
constexpr uint8_t kCategoryRotorcraft = 0x17; // A7
constexpr uint8_t kCategoryGlider = 0x21;     // B1
constexpr uint8_t kCategoryLighterThanAir = 0x22;  // B2: balloons, blimps

/** "A1" -> 0x11; anything else -> 0. */
uint8_t packCategory(const char* text);
/** "7700" -> 7700; anything that isn't four octal digits -> 0. */
uint16_t parseSquawk(const char* text);
/** "a1b2c3" -> 0xA1B2C3, "~1234ab" -> 0x1234AB | kIcaoNonIcaoBit; else 0. */
uint32_t parseIcaoHex(const char* text);
/** True for 7500, 7600 and 7700. */
bool isEmergencySquawk(uint16_t squawk);
/** ADS-B "emergency" status string that counts as an emergency. */
bool isEmergencyStatus(const char* status);

constexpr size_t kMaxAircraft = 64;

/** Create the internal lock. Call once before any fetch/snapshot. */
void init();

/**
 * Copy the current aircraft into `out` (up to `max_out`) and report the fetch
 * timestamp, all under a lock — safe to call from a different thread than the
 * one running fetchUpdate(). Returns the number copied.
 */
size_t snapshotAircraft(Aircraft* out, size_t max_out,
                        unsigned long* out_last_update_ms);

size_t aircraftCount();
const Aircraft* aircraftList();

/**
 * millis() timestamp of the last successful fetch (0 before the first). The
 * stored lat/lon are the values as of this time; callers can dead-reckon
 * newer positions from track_deg/gs_knots and the elapsed time.
 */
unsigned long lastUpdateMs();

/** Hook invoked during long HTTP I/O (e.g. wifiLoop). Optional. */
using PollFn = void (*)();
void setPollFn(PollFn fn);

/** Fetch aircraft within fetch_radius_km of center_lat/lon from adsb.fi. */
bool fetchUpdate(double center_lat, double center_lon, float fetch_radius_km);

/** Result of the most recent fetch: HTTP status, or a negative
 *  HTTPClient / services::http error. 0 before the first attempt. */
int lastFetchStatus();
/** Free heap (bytes) when the most recent fetch finished. */
unsigned lastFetchFreeHeap();

}  // namespace services::adsb
