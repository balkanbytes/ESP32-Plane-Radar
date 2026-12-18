# Plane Radar

<img width="800" height="450" alt="plane-radar" src="https://github.com/user-attachments/assets/716d0992-dab8-47ba-8f1a-2aec7f607419" />

**3D printed case (STL + assembly):** [MakerWorld](https://makerworld.com/en/models/2872376-esp32-plane-radar-live-ads-b-on-a-round-display#profileId-3207083) · **Firmware:** [Releases](https://github.com/MatixYo/ESP32-Plane-Radar/releases)

Firmware for an **ESP32-C3 Super Mini** and a **1.28″ round GC9A01** display (240×240). Shows a circular **ADS-B radar** around your configured location, with **WiFiManager** for first-time setup.

## What it does

1. **Wi‑Fi setup** (if needed) — captive portal on AP **`PlaneRadar-Setup`**
2. **Radar** — live aircraft from [adsb.fi](https://opendata.adsb.fi/) on a sonar-style grid

After Wi‑Fi is saved, the device reconnects automatically; the radar runs in the main loop with periodic ADS-B updates (~5 s).

## Controls (BOOT, GPIO 9, active LOW)

| Action | Effect |
|--------|--------|
| **Short tap** | Cycle range preset (5 → 10 → 15 → 25 km); saved to flash |
| **Hold 3 s** | Clear Wi‑Fi, location, and units; reboot into setup portal |

During setup you can also hold BOOT at power-on to force a credential reset (same as the long press).

## Wi‑Fi setup portal

**First-time setup** (no saved Wi‑Fi):

1. Connect to **`PlaneRadar-Setup`**
2. Open **`http://plane-radar.local`** (preferred) or **`http://192.168.4.1`** — both are shown on the yellow setup screen; captive portal may open automatically
3. Set home Wi‑Fi, then save

**Reconfigure anytime** (after the device is on your network):

1. Open **`http://plane-radar.local`** or **`http://<device-ip>`** (e.g. from your router or serial log at boot)
2. Tap **Setup (location, range, display)** to change location, range, units, runways or altitude colors and save — the Wi‑Fi connection is left alone. **Configure WiFi** has the same fields plus Wi‑Fi, and reconnects on save.

The same portal runs on the setup AP and on the device’s LAN IP while connected to Wi‑Fi. mDNS hostname is `plane-radar` → **plane-radar.local** (`kPortalHostname` in `config.h`). Some clients resolve `.local` slowly; use the IP if needed.

**Custom fields** (stored in NVS):

| Field | Purpose |
|-------|---------|
| **Home location (lat, lon)** | Radar center and ADS-B query position, as one pasted string: Google Maps (`42.50480, -71.19560`, right-click or long-press → click the coordinates) or Apple Maps (`42.5048° N, 71.1956° W`). Invalid text keeps the previous location. Defaults in `config.h` until set |
| **Radar range** | Same presets as the BOOT tap (5 / 10 / 15 / 25 km ring label); handy when the case covers BOOT |
| **Display distances in miles** | Ring scale label in **mi** instead of **km** (e.g. `6mi` vs `10km`) |
| **Show airport runways** | Major-airport runway overlay on the radar (off to hide) |
| **Color aircraft by altitude** | Symbol color by altitude band (see below); off = all red |

After a reset, the device reboots and shows the setup screen immediately (no “Connecting” loop on stale credentials).

## Radar display

### Grid

- Dark blue background, subdued green rings and crosshairs
- White **N / S / E / W** at the bezel; range label on the **east** spoke (ring 3 = ¾ of outer radius)
- White center dot

Layout and colors: `include/ui/radar_theme.h`.

### Range presets

| Ring 3 label | Outer radius (aircraft scale) |
|------------|-------------------------------|
| 5 km / 3 mi | ~6.7 km |
| 10 km / 6 mi | ~13.3 km (default) |
| 15 km / 9 mi | ~20 km |
| 25 km / 16 mi | ~33.3 km |

Preset and miles/km choice persist across reboot (`planeradar` NVS namespace).

### Runways

- Major airports from OurAirports (`large_airport`), plus any idents in `EXTRA_IDENTS` in `scripts/build_large_airports.py` (ships with `KBED`, Hanscom Field); all open runway strips in range (helipads excluded)
- Teal runway lines with one ICAO label per airport (e.g. `KJFK`); toggle in the Wi‑Fi setup portal
- Update the embedded list: `python3 scripts/build_large_airports.py`

### Aircraft

- **Inside the outer ring** — red heading triangle, magenta speed vector (clipped at the ring), callsign / type / altitude tags
- **Outside the ring** (still within ADS-B fetch) — small **dot on the screen rim** at the correct bearing (direction cue; not distance-accurate past the ring)
- **Altitude colors** (portal toggle, on by default) — triangle and rim dot are **red** below 5,000 ft (traffic you can usually see), **green** from 5,000 to 17,999 ft, **white** at 18,000 ft and above (cruise). Green and white have equal red and blue, so they look the same on panels that swap R/B
- **Tags** — placed toward the **center**: west (left) → tag on the **right** of the symbol; east (right) → tag on the **left**. A tag that would cover another tag, another aircraft, an airport label or the range label moves to the nearest free spot that is still on screen (other side, or up to one tag height up/down) and gets a thin grey leader line to its aircraft

As range decreases (or aircraft approach), targets move inward; beyond-ring dots become full symbols when they cross the outer ring.

### ADS-B

- Source: `https://opendata.adsb.fi/api/v3/`
- Fetch radius: `ui::radar::fetchRadiusKm()` — scales with the active preset to roughly the screen edge (so rim dots have data)
- Poll interval: `kAdsbFetchIntervalMs` (5 s) in `config.h`
- Ground aircraft hidden by default (`kAdsbShowGroundAircraft`)

## CrowPanel 2.1″ version (ESP32-S3, 480×480)

The same firmware also builds for the **Elecrow CrowPanel 2.1″ HMI ESP32 Rotary Display** (ESP32-S3R8, 16 MB flash, 8 MB PSRAM, 2.1″ 480×480 round IPS, rotary knob, own case). No wiring or printing is needed.

<img width="400" alt="CrowPanel 2.1 preview at the 16 mi range" src="docs/crowpanel21-preview.png" />

*Rendered on a PC from the firmware's own drawing code at 480×480, using a real adsb.fi snapshot north-west of Boston (two Hanscom arrivals west, Logan traffic south-east).*

### Controls

| Action | Effect |
|--------|--------|
| **Turn knob** | Clockwise → larger range, counter-clockwise → smaller (5 / 10 / 15 / 25 km); saved to flash |
| **Press knob** | Cycle range preset (same as BOOT tap on the C3) |
| **Hold knob 3 s** | Clear Wi‑Fi, location, and units; reboot into setup portal |

The case's **BOOT** and **RESET** buttons are only used for flashing.

### Flash

1. Connect the CrowPanel's USB‑C port to the computer.
2. Hold **BOOT**, tap **RESET**, release **BOOT** (download mode).
3. Flash `plane-radar-crowpanel21-*.bin` from **Releases** (or `.pio/build/crowpanel21/firmware.factory.bin` from your own build) at **0x0** with [esptool-js](https://espressif.github.io/esptool-js/) in Chrome/Edge.
4. Tap **RESET**. Wi‑Fi setup is the same as above.

Or build and upload with PlatformIO:

```bash
pio run -e crowpanel21 -t upload
pio device monitor -e crowpanel21
```

The `crowpanel21` env uses the [pioarduino](https://github.com/pioarduino/platform-espressif32) platform (Arduino‑ESP32 3.3.x), which PlatformIO downloads automatically.

To go back to Elecrow's demo, flash `factory_firmware/firmware/RotaryScreen_2_1_*_merged.bin` from [Elecrow's repo](https://github.com/Elecrow-RD/CrowPanel-2.1inch-HMI-ESP32-Rotary-Display-480-480-IPS-Round-Touch-Knob-Screen) at 0x0.

### How it is put together

- **Panel:** Arduino_GFX 1.6.7 with the exact settings from Elecrow's factory firmware: ST7701 init sequence over 3‑wire SPI (GPIO 16/2/1), RGB bus pins and timing, 12 MHz pixel clock, DMA bounce buffers, MADCTL BGR, LCD power/reset through the PCF8574 (I2C 0x21 on GPIO 38/39), backlight PWM on GPIO 6.
- **Drawing:** unchanged LovyanGFX UI code drawn into a 480×480 RGB565 canvas in PSRAM; `displayPresent()` copies it to the panel once per frame, so there is no flicker.
- **Layout:** the 480 px values are in `include/ui/radar_theme.h` (geometry 2×, text ~1.75× the 240 px design). Text uses Noto Sans Bold 36 (`data/ui_font_36.vlw`, same TFT_eSPI set as the 15 px font).
- **Knob:** encoder on GPIO 42/4 sampled every 2 ms, push switch on PCF8574 P5 (`src/hardware/crowpanel21_io.cpp`).
- **Wi‑Fi:** full TX power (the 8.5 dBm limit is only for the C3 Super Mini).

If something looks off on first boot, these switches are in `include/config.h` (CrowPanel section):

| Symptom | Setting |
|---------|---------|
| Red and blue swapped | `kPanelSwapRedBlue` |
| Knob zooms the wrong way | `kEncoderReverse` |
| Too bright / too dim | `kBacklightDuty` (0–255) |

## Configuration

Edit **`include/config.h`** for hardware and behavior:

| Area | Keys / notes |
|------|----------------|
| Portal | `kPortalApName`, `kPortalIp`, `kPortalHostname` / `kPortalHostUrl` (mDNS; needs `-DWM_MDNS` in `platformio.ini`) |
| Wi‑Fi timing | connect attempts, reconnect grace, portal timeout (`0` = no timeout) |
| BOOT | `kBootPin`, `kBootResetHoldMs`, `kBootTapMinMs` |
| Display SPI | pins, `kDisplayInvert`, `kDisplayRgbOrder`, `kDisplaySpiWriteHz` |
| Default location | `kDefaultRadarLat`, `kDefaultRadarLon` (until portal overrides) |
| ADS-B | `kAdsbFetchIntervalMs`, `kAdsbShowGroundAircraft` |

Range presets: `include/ui/radar_range.h` (`kRangePresets`).

## Project layout

```
include/
  config.h
  hardware/
    lgfx_config.hpp       — GC9A01 device (C3) or 480×480 canvas (CrowPanel)
    display.h
    display_font.h
    crowpanel21_io.h      — CrowPanel PCF8574 + knob
  data/
    large_airports.h
  ui/
    radar_theme.h
    radar_range.h
    radar_display.h
    runway_overlay.h
    status_screens.h
  services/
    wifi_setup.h
    radar_location.h
    adsb_client.h
data/
  ui_font.vlw              — embedded smooth UI font (Noto Sans Bold 15)
  ui_font_36.vlw           — CrowPanel UI font (Noto Sans Bold 36)
scripts/
  build_large_airports.py
src/
  main.cpp
  data/
    large_airports_data.cpp
  hardware/
  ui/
  services/
```

## Wiring (GC9A01 ↔ ESP32-C3 Super Mini)

| Display | ESP32-C3 |
|---------|----------|
| VCC | 3V3 |
| GND | GND |
| RST | GPIO **0** |
| CS | GPIO **1** |
| DC | GPIO **10** |
| SDA (MOSI) | GPIO **3** |
| SCL (SCLK) | GPIO **4** |
| BOOT (user) | GPIO **9** |

## Build

```bash
pio run -t upload
pio device monitor
```

- PlatformIO env: **`supermini`**
- Serial: **115200** baud
- USB CDC on boot enabled in `platformio.ini` for the Super Mini

### Web-flashable release image

Single `.bin` for [esptool-js](https://espressif.github.io/esptool-js/) and similar tools (ESP32-C3, 4 MB, flash at **0x0**):

```bash
chmod +x scripts/merge-firmware.sh   # once
./scripts/merge-firmware.sh
```

Writes `release/plane-radar-merged.bin`. Skip rebuild if firmware is already built:

```bash
./scripts/merge-firmware.sh --no-build
```

Or via PlatformIO only (output: `.pio/build/supermini/firmware-merged.bin`):

```bash
pio run -e supermini
pio run -t merge -e supermini
```

Put the board in download mode (hold **BOOT**, tap **RESET**), then flash with Chrome/Edge over USB.

### CI and releases (GitHub Actions)

| Workflow | When | Output |
|----------|------|--------|
| [Build](.github/workflows/build.yml) | Push / PR to `main` | Artifacts `plane-radar-supermini` and `plane-radar-crowpanel21` (merged + split `.bin` files, ~90 days) |
| [Release](.github/workflows/release.yml) | Git tag `v*` (e.g. `v1.0.0`) | GitHub Release assets `plane-radar-v1.0.0.bin` and `plane-radar-crowpanel21-v1.0.0.bin` + `.sha256` |

To ship a version users can download:

```bash
git tag v1.0.0
git push origin v1.0.0
```

The release workflow builds firmware in CI and attaches the merged image to the release. Download from **Releases** on GitHub, then flash at **0x0** (ESP32-C3, 4 MB).

## Dependencies

- [LovyanGFX](https://github.com/lovyan03/LovyanGFX)
- [WiFiManager](https://github.com/tzapu/WiFiManager)
- [ArduinoJson](https://github.com/bblanchon/ArduinoJson)
- [GFX Library for Arduino](https://github.com/moononournation/Arduino_GFX) 1.6.7 (CrowPanel panel driver only)
