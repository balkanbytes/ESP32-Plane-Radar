#pragma once

#include <LovyanGFX.hpp>

namespace ui::runway {

struct LabelBox {
  int left;
  int top;
  int right;
  int bottom;
};

void drawLargeAirportRunways(lgfx::LGFXBase& gfx);

/** Airport ICAO labels drawn by the last drawLargeAirportRunways() call. */
size_t airportLabelCount();
const LabelBox& airportLabel(size_t i);

}  // namespace ui::runway
