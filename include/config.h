#pragma once

#include <cstddef>
#include <cstdint>

#include <driver/gpio.h>

namespace config {

// --- Wi-Fi portal ---
constexpr char kPortalApName[] = "PlaneRadar-Setup";
constexpr char kPortalIp[] = "192.168.4.1";
/** mDNS host (no ".local" suffix); browser: http://plane-radar.local */
constexpr char kPortalHostname[] = "plane-radar";
constexpr char kPortalHostUrl[] = "plane-radar.local";

/** Per-attempt STA connect wait (ms); retried kWifiConnectAttempts times. */
constexpr unsigned long kWifiConnectAttemptMs = 15000;
constexpr uint8_t kWifiConnectAttempts = 3;
/** With a second network saved: each boot try is this long, alternating between
 *  the two, and a try ends early once the network is reported missing. */
constexpr unsigned long kWifiDualAttemptMs = 10000;
constexpr unsigned long kWifiGiveUpCheckMs = 2000;  // ignore status this early in a try
constexpr unsigned long kWifiPortalTimeoutSec = 0;  // 0 = no timeout while configuring
constexpr unsigned long kWifiConnectingFrameMs = 50;
/** Wait after disconnect before reconnecting (avoids portal on brief drops). */
constexpr unsigned long kWifiDownGraceMs = 4000;
/** Minimum interval between background reconnect tries. */
constexpr unsigned long kWifiReconnectIntervalMs = 15000;

#if defined(BOARD_CROWPANEL21)

// =====================================================================
// Elecrow CrowPanel 2.1" rotary display (ESP32-S3R8, ST7701 480×480 RGB)
// Pin map and panel timing taken from Elecrow's factory firmware
// (Elecrow-RD/CrowPanel-2.1inch-HMI-ESP32-Rotary-Display-…, RotaryScreen_2_1.ino).
// =====================================================================

// --- User input: knob push switch (PCF8574 P5) stands in for the C3 BOOT button ---
constexpr gpio_num_t kBootPin = GPIO_NUM_0;  // unused on this board (BOOT = download mode)
constexpr unsigned long kBootResetHoldMs = 3000UL;
/** Ignore knob presses shorter than this (debounce). */
constexpr unsigned long kBootTapMinMs = 40UL;
/** Reset hint shown on the "Could not connect" screen. */
constexpr char kResetHoldText[] = "Hold knob 3 sec";

// Rotary encoder (direct GPIO); sampled every 2 ms like the factory firmware.
constexpr gpio_num_t kEncoderPinA = GPIO_NUM_42;
constexpr gpio_num_t kEncoderPinB = GPIO_NUM_4;
/** Flip if turning clockwise zooms the wrong way. */
constexpr bool kEncoderReverse = false;

// I2C bus: PCF8574 I/O expander (LCD power/reset, knob switch).
constexpr gpio_num_t kI2cSda = GPIO_NUM_38;
constexpr gpio_num_t kI2cScl = GPIO_NUM_39;
constexpr uint8_t kPcf8574Addr = 0x21;
constexpr uint8_t kPcfBitLcdPower = 3;
constexpr uint8_t kPcfBitLcdReset = 4;
constexpr uint8_t kPcfBitKnobSwitch = 5;  // active LOW

// --- Display: ST7701 2.1" round 480×480, 16-bit RGB bus ---
constexpr int kDisplayWidth = 480;
constexpr int kDisplayHeight = 480;

// ST7701 3-wire SPI (init commands only).
constexpr int8_t kPanelSpiCs = 16;
constexpr int8_t kPanelSpiSck = 2;
constexpr int8_t kPanelSpiSda = 1;

// RGB bus.
constexpr int8_t kPanelDe = 40;
constexpr int8_t kPanelVsync = 7;
constexpr int8_t kPanelHsync = 15;
constexpr int8_t kPanelPclk = 41;
constexpr int8_t kPanelR[5] = {46, 3, 8, 18, 17};
constexpr int8_t kPanelG[6] = {14, 13, 12, 11, 10, 9};
constexpr int8_t kPanelB[5] = {5, 45, 48, 47, 21};
constexpr int32_t kPanelPclkHz = 12000000;
/** Two internal-RAM DMA bounce buffers of this many pixels (keeps scan-out
 *  stable while Wi-Fi and the CPU are also using PSRAM). */
constexpr size_t kPanelBounceBufferPx = 480 * 20;

/** The factory firmware swaps the red/blue fields of RGB565 for this panel
 *  (with MADCTL BGR set). Flip if red and blue come out swapped. */
constexpr bool kPanelSwapRedBlue = true;

constexpr gpio_num_t kBacklightPin = GPIO_NUM_6;
/** Backlight PWM duty 0–255 (factory default 204 ≈ 80%). */
constexpr uint8_t kBacklightDuty = 204;
/** Ambient LED (GPIO43, also UART0 TX); driven low so it stays off. */
constexpr gpio_num_t kAmbientLedPin = GPIO_NUM_43;

// Same polarity/order flags as the C3 build; colors are handled in the
// RGB-bus copy instead, so the GC9A01 red/blue workaround stays off.
constexpr bool kDisplayInvert = false;
constexpr bool kDisplayRgbOrder = false;

/** Status-screen VLW scale: 36 px font here vs 15 px on the C3, drawn ~1.75×. */
constexpr float kStatusVlwScale = 15.0f * 1.75f / 36.0f;

/** The C3 Super Mini needs reduced TX power; the CrowPanel does not. */
constexpr bool kLimitWifiTxPower = false;

#else  // ESP32-C3 Super Mini + GC9A01 (original board)

// --- BOOT button (ESP32-C3 Super Mini, active LOW) ---
constexpr gpio_num_t kBootPin = GPIO_NUM_9;
constexpr unsigned long kBootResetHoldMs = 3000UL;
/** Ignore BOOT taps shorter than this (debounce). */
constexpr unsigned long kBootTapMinMs = 40UL;
/** Reset hint shown on the "Could not connect" screen. */
constexpr char kResetHoldText[] = "Hold BOOT 3 sec";

/** Status-screen VLW scale (1.0 = sizes as designed for the 15 px font). */
constexpr float kStatusVlwScale = 1.0f;

/** Super Mini antenna/regulator quirk: run Wi-Fi at 8.5 dBm. */
constexpr bool kLimitWifiTxPower = true;

// --- Display: GC9A01 1.28" round 240×240 (SPI) ---
constexpr gpio_num_t kDisplayPinRst = GPIO_NUM_0;
constexpr gpio_num_t kDisplayPinCs = GPIO_NUM_1;
constexpr gpio_num_t kDisplayPinDc = GPIO_NUM_10;
constexpr gpio_num_t kDisplayPinMosi = GPIO_NUM_3;  // display SDA
constexpr gpio_num_t kDisplayPinSclk = GPIO_NUM_4;  // display SCL

constexpr int kDisplayWidth = 240;
constexpr int kDisplayHeight = 240;

constexpr uint32_t kDisplaySpiWriteHz = 40000000;
// GC9A01 modules often need invert + BGR for correct black/green output
constexpr bool kDisplayInvert = true;
constexpr bool kDisplayRgbOrder = true;

#endif  // BOARD_CROWPANEL21

// --- Radar center defaults (overridden via WiFi setup portal) ---
constexpr double kDefaultRadarLat = 52.3676;
constexpr double kDefaultRadarLon = 4.9041;

/** Poll adsb.fi (API public limit: 1 req/s). */
constexpr unsigned long kAdsbFetchIntervalMs = 5000;

/** Restart if fetches that had worked fail for this long with Wi-Fi up. */
constexpr unsigned long kFetchFailRestartMs = 3UL * 60UL * 1000UL;

/** Route lookups (adsbdb.com) per fetch cycle, nearest aircraft first. */
constexpr size_t kRouteLookupsPerCycle = 3;
/** No lookup starts later than this into the wait between fetches (ms). */
constexpr unsigned long kRouteLookupWindowMs = 3000;
/** Redraw cadence; aircraft are dead-reckoned along their track/speed so motion
 *  is smooth. ~4 Hz = 250 ms (panel scanout caps at ~24 Hz; the full-frame
 *  recompose+present is the practical limit ~10-15 Hz). */
constexpr unsigned long kRadarRedrawIntervalMs = 250;
/** Redraw interval while the radar sweep is on, so the beam moves smoothly
 *  (aircraft positions are dead-reckoned every frame either way). */
constexpr unsigned long kSweepRedrawIntervalMs = 80;
/** How often the serial log reports frame rate and frame time. */
constexpr unsigned long kFrameStatsIntervalMs = 10000;
/** Legacy scale unused — fetch uses radar::fetchRadiusKm() to screen edge. */
constexpr float kAdsbFetchRadiusScale = 1.0f;
/** false = hide aircraft with alt_baro "ground"; true = show them too. */
constexpr bool kAdsbShowGroundAircraft = false;

// --- UI colors (RGB565) — status screens ---
constexpr uint16_t kColorBlack = 0x0000;
constexpr uint16_t kColorYellow = 0xFFE0;
constexpr uint16_t kTextOnYellow = kColorBlack;
constexpr uint16_t kTextOnBlack = 0xFFFF;

}  // namespace config
