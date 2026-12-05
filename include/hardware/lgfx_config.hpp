#pragma once

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

#include "config.h"

#if defined(BOARD_CROWPANEL21)

/**
 * CrowPanel 2.1": the ST7701 panel is driven over its RGB bus by Arduino_GFX
 * (the same driver and settings as Elecrow's factory firmware). All drawing
 * goes to this full-screen 480×480 RGB565 canvas in PSRAM; present() copies it
 * to the panel in one pass, so frames never show a half-drawn state.
 */
class LGFX : public lgfx::LGFX_Sprite {
 public:
  LGFX() = default;

  /** Power up and reset the panel, start the RGB bus, allocate the canvas. */
  bool init();
  /** Backlight duty 0–255 (applied once the first frame is on screen). */
  void setBrightness(uint8_t duty);
  /** Copy the canvas to the panel. */
  void present();

 private:
  uint8_t backlight_duty_ = config::kBacklightDuty;
  bool backlight_on_ = false;
};

#else

/** LovyanGFX device: GC9A01 on SPI. Pin values come from config.h. */
class LGFX : public lgfx::LGFX_Device {
  lgfx::Bus_SPI _bus;
  lgfx::Panel_GC9A01 _panel;

public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = SPI2_HOST;
      cfg.freq_write = config::kDisplaySpiWriteHz;
      cfg.pin_sclk = static_cast<int>(config::kDisplayPinSclk);
      cfg.pin_mosi = static_cast<int>(config::kDisplayPinMosi);
      cfg.pin_miso = -1;
      cfg.pin_dc = static_cast<int>(config::kDisplayPinDc);
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = static_cast<int>(config::kDisplayPinCs);
      cfg.pin_rst = static_cast<int>(config::kDisplayPinRst);
      cfg.invert = config::kDisplayInvert;
      cfg.rgb_order = config::kDisplayRgbOrder;
      _panel.config(cfg);
    }
    setPanel(&_panel);
  }
};

#endif  // BOARD_CROWPANEL21
