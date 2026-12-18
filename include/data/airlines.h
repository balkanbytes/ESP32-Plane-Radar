#pragma once

#include <cstddef>

namespace data::airlines {

struct Airline {
  char code[4];      // ICAO three-letter designator
  const char* name;  // short name for the flight card ("United")
};

constexpr size_t kAirlineCount = 96;
extern const Airline kAirlines[kAirlineCount];  // sorted by code

/** Airline for a callsign's first three letters ("UAL1496" -> United), or nullptr. */
const Airline* findByCallsign(const char* callsign);

}  // namespace data::airlines
