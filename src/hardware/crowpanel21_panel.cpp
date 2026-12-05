#if defined(BOARD_CROWPANEL21)

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <esp_heap_caps.h>

#include <algorithm>

#include "config.h"
#include "hardware/crowpanel21_io.h"
#include "hardware/lgfx_config.hpp"

namespace {

constexpr int kChunkLines = 20;

Arduino_DataBus* s_init_bus = nullptr;
Arduino_ESP32RGBPanel* s_rgb_bus = nullptr;
Arduino_RGB_Display* s_panel = nullptr;
uint16_t* s_chunk = nullptr;  // internal RAM staging for one band of rows

/** Canvas pixel (LovyanGFX stores RGB565 byte-swapped) → panel pixel. */
inline uint16_t toPanelPixel(uint16_t stored) {
  const uint16_t c = __builtin_bswap16(stored);
  if (!config::kPanelSwapRedBlue) {
    return c;
  }
  return static_cast<uint16_t>((c & 0x07E0) | ((c & 0x001F) << 11) |
                               ((c & 0xF800) >> 11));
}

/** Panel power and reset through the PCF8574, as in the factory firmware. */
void powerUpPanel() {
  crowpanel::ioInit();
  crowpanel::setPcfBit(config::kPcfBitLcdPower, true);
  delay(100);
  crowpanel::setPcfBit(config::kPcfBitLcdReset, true);
  delay(100);
  crowpanel::setPcfBit(config::kPcfBitLcdReset, false);
  delay(120);
  crowpanel::setPcfBit(config::kPcfBitLcdReset, true);
  delay(120);
}

}  // namespace

bool LGFX::init() {
  pinMode(config::kAmbientLedPin, OUTPUT);
  digitalWrite(config::kAmbientLedPin, LOW);
  ledcAttach(config::kBacklightPin, 5000, 8);
  ledcWrite(config::kBacklightPin, 0);  // dark until the first frame is ready

  powerUpPanel();

  s_init_bus = new Arduino_SWSPI(GFX_NOT_DEFINED /* DC: 9-bit SPI */,
                                 config::kPanelSpiCs, config::kPanelSpiSck,
                                 config::kPanelSpiSda, GFX_NOT_DEFINED);
  s_rgb_bus = new Arduino_ESP32RGBPanel(
      config::kPanelDe, config::kPanelVsync, config::kPanelHsync,
      config::kPanelPclk, config::kPanelR[0], config::kPanelR[1],
      config::kPanelR[2], config::kPanelR[3], config::kPanelR[4],
      config::kPanelG[0], config::kPanelG[1], config::kPanelG[2],
      config::kPanelG[3], config::kPanelG[4], config::kPanelG[5],
      config::kPanelB[0], config::kPanelB[1], config::kPanelB[2],
      config::kPanelB[3], config::kPanelB[4],
      1 /* hsync polarity */, 10 /* front porch */, 4 /* pulse width */,
      20 /* back porch */, 1 /* vsync polarity */, 10 /* front porch */,
      4 /* pulse width */, 20 /* back porch */, 0 /* pclk active neg */,
      config::kPanelPclkHz, false /* native endian */, 0 /* de idle high */,
      0 /* pclk idle high */, config::kPanelBounceBufferPx);
  s_panel = new Arduino_RGB_Display(
      config::kDisplayWidth, config::kDisplayHeight, s_rgb_bus, 0 /* rotation */,
      true /* auto flush */, s_init_bus, GFX_NOT_DEFINED /* reset via PCF8574 */,
      st7701_type5_init_operations, sizeof(st7701_type5_init_operations));

  if (!s_panel->begin()) {
    Serial.println("crowpanel: RGB panel init failed");
    return false;
  }
  // MADCTL with the BGR bit set, exactly as the factory firmware does.
  s_init_bus->beginWrite();
  s_init_bus->writeCommand(0x36);
  s_init_bus->write(0x08);
  s_init_bus->endWrite();
  s_panel->fillScreen(0x0000);

  s_chunk = static_cast<uint16_t*>(heap_caps_malloc(
      sizeof(uint16_t) * config::kDisplayWidth * kChunkLines,
      MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (s_chunk == nullptr) {
    Serial.println("crowpanel: staging buffer alloc failed");
    return false;
  }

  setPsram(true);
  setColorDepth(lgfx::color_depth_t::rgb565_2Byte);
  if (!createSprite(config::kDisplayWidth, config::kDisplayHeight)) {
    Serial.println("crowpanel: 480x480 canvas alloc failed (PSRAM?)");
    return false;
  }
  fillScreen(0x0000);
  Serial.printf("crowpanel: panel up, PSRAM free %u\n",
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
  return true;
}

void LGFX::setBrightness(uint8_t duty) {
  backlight_duty_ = duty;
  if (backlight_on_) {
    ledcWrite(config::kBacklightPin, duty);
  }
}

void LGFX::present() {
  if (s_panel == nullptr || s_chunk == nullptr) {
    return;
  }
  const auto* src = static_cast<const uint16_t*>(getBuffer());
  if (src == nullptr) {
    return;
  }
  const int w = width();
  const int h = height();
  for (int y = 0; y < h; y += kChunkLines) {
    const int lines = std::min(kChunkLines, h - y);
    const uint16_t* row = src + static_cast<size_t>(y) * w;
    const int count = lines * w;
    for (int i = 0; i < count; ++i) {
      s_chunk[i] = toPanelPixel(row[i]);
    }
    s_panel->draw16bitRGBBitmap(0, y, s_chunk, w, lines);
  }
  if (!backlight_on_) {
    ledcWrite(config::kBacklightPin, backlight_duty_);
    backlight_on_ = true;
  }
}

#endif  // BOARD_CROWPANEL21
