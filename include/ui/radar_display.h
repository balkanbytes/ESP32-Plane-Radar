#pragma once

#include <cstdint>

namespace ui {

/** Draw the static sonar/radar grid (black disc, green overlay, labels). */
void radarDisplayDraw();

/** Redraw aircraft only (blits cached grid; no full-screen clear). */
void radarDisplayRefreshAircraft();
/** Microseconds the last frame took to send to the panel (C3 frame buffer). */
uint32_t radarDisplayLastPushUs();

}  // namespace ui
