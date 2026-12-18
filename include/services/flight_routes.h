#pragma once

#include <cstddef>

#include "services/adsb_client.h"

/**
 * Origin/destination lookup for airline callsigns via adsbdb.com
 * (https://www.adsbdb.com, route data by David Taylor and Jim Mason).
 *
 * Lookups run on the ADS-B fetch task in the gap between fetches, a few per
 * cycle, nearest aircraft first. Results (including "unknown") are cached per
 * callsign so each flight is asked about once. After every fetch each cached
 * route is checked against the aircraft's position and direction of travel,
 * and only shown while both fit -- crowd-sourced route databases go stale as
 * airlines renumber flights, and this hides the answers that obviously are.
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

/**
 * Any thread: the cached route for `callsign`, if it is consistent with where
 * the aircraft was and which way it was flying at the last fetch.
 */
bool find(const char* callsign, Route* out);

/**
 * Three letters then a digit (JBU1234, DAL5): the shape route databases key
 * on. False for on-demand charter and fractional operators (NetJets, Flexjet,
 * PlaneSense/Cobalt Air, ...), whose flight numbers don't stand for a fixed
 * route, so any database answer for them is a guess.
 */
bool isRoutableCallsign(const char* callsign);

/**
 * True unless the aircraft is clearly flying away from `dest`: checked only
 * when it is moving (80 kt or more) and the destination is over 80 km away,
 * so departures turning out and arrivals being vectored aren't penalized.
 * Allows 100 degrees between the track and the bearing to the destination.
 */
bool headingConsistent(float lat, float lon, float track_deg, float gs_knots,
                       float dest_lat, float dest_lon);

/**
 * True when the aircraft is flying back toward the route's origin -- a route
 * stored the wrong way round (adsbdb had Cape Air 2112 as Lebanon -> Boston
 * while it was climbing out of Boston toward Lebanon). Checked only when it is
 * moving (80 kt+), more than 30 km from the destination (arrivals are vectored
 * near it) and more than 80 km from the origin; "toward" is within 80 degrees.
 */
bool headedBackToOrigin(float lat, float lon, float track_deg, float gs_knots,
                        float origin_lat, float origin_lon, float dest_lat,
                        float dest_lon);

/** Initial great-circle bearing from point 1 to point 2, 0-360 degrees. */
float bearingDeg(float lat1, float lon1, float lat2, float lon2);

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
