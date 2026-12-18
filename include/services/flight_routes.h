#pragma once

#include <cstddef>

#include "services/adsb_client.h"

/**
 * Origin/destination lookup for airline callsigns via adsbdb.com
 * (https://www.adsbdb.com, route data by David Taylor and Jim Mason).
 *
 * Lookups run on the ADS-B fetch task in the gap between fetches, a few per
 * cycle, nearest aircraft first. Results (including "unknown") are cached per
 * callsign so each flight is asked about once. A route is only reported when
 * the aircraft's position is plausibly between the two airports, which drops
 * the stale entries every crowd-sourced route database has.
 */
namespace services::routes {

struct Route {
  /** IATA code when the airport has one (BOS), else ICAO (KBED). */
  char from[5];
  char to[5];
};

/** Create the cache lock. Call once at boot. */
void init();

/**
 * Fetch task: look up routes for routable callsigns that aren't cached yet.
 * Makes at most `max_lookups` requests and starts none at or after
 * `deadline_ms` (a millis() value).
 */
void lookupPending(const adsb::Aircraft* planes, size_t count,
                   double center_lat, double center_lon, size_t max_lookups,
                   unsigned long deadline_ms);

/** Any thread: the cached route for `callsign`, if a plausible one is known. */
bool find(const char* callsign, Route* out);

/** Three letters then a digit (JBU1234, DAL5): the shape route databases key on. */
bool isRoutableCallsign(const char* callsign);

/**
 * True when an aircraft at (lat, lon) is roughly on the way between origin and
 * destination: going via its position adds no more than 20% + 100 km to the
 * direct great-circle distance.
 */
bool isPlausible(float lat, float lon, float origin_lat, float origin_lon,
                 float dest_lat, float dest_lon);

/** Great-circle distance in km. */
float distanceKm(float lat1, float lon1, float lat2, float lon2);

}  // namespace services::routes
