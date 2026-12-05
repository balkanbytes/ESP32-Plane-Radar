#pragma once

#include "hardware/lgfx_config.hpp"

extern LGFX tft;

void displayInit();

/** Push the finished frame to the panel. No-op where tft draws straight to
 *  the panel (C3 / GC9A01); copies the canvas on the CrowPanel. */
void displayPresent();
