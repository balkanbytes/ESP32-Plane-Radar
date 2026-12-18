# Plane Radar

A small desk radar that shows the planes flying around your house. A tiny ESP32-C3 board gets live plane positions from adsb.fi over your Wi-Fi every 5 seconds and shows them on a 1.28" round screen.

This is my fork of [ESP32 Plane Radar](https://github.com/MatixYo/ESP32-Plane-Radar) by MatixYo. The hardware design, the case and the original firmware are theirs, so give that repo a star too. I added flight routes, a flight card for nearby planes, trails and a few other things, listed further down.

![Three screens: normal traffic, the card for a nearby plane, and an emergency](docs/c3-screens.png)

The screens above are drawn by the firmware's own display code with made-up traffic.

## What you need

- [ESP32-C3 Super Mini](https://www.amazon.com/Teyleten-Robot-Development-Supermini-Bluetooth/dp/B0D47G24W3) (3-pack on Amazon)
- [1.28" round display](https://www.amazon.com/Teyleten-Robot-Display-Interface-240x240/dp/B0B7TFRNN1) (3-pack on Amazon). If you get a different one, it has to be the 7-pin GC9A01 kind.
- A 3D printed case: the original [on MakerWorld](https://makerworld.com/en/models/2872376-esp32-plane-radar-live-ads-b-on-a-round-display#profileId-3207083) or the [radar station remix](https://makerworld.com/en/models/2898321)
- 7 short wires and a soldering iron. A pigtail from an old 6S balance lead works great, since it has exactly 7 wires.
- A USB-C cable and a phone charger to power it

The two 3-packs make three radars, so you can split them with friends.

## Wiring

Solder the display to the board like this:

| Display | ESP32-C3 |
|---------|----------|
| VCC | 3.3 |
| GND | G |
| RST | 0 |
| CS | 1 |
| DC | 10 |
| SDA | 3 |
| SCL | 4 |

The numbers are what's printed next to the pins on the board. If your display has an eighth pin labeled BL or BLK, connect it to 3.3 too.

<img src="docs/photos/wiring-top.jpg" width="400" alt="ESP32-C3 with a 7-wire pigtail soldered on, next to the round display"> <img src="docs/photos/wiring-side.jpg" width="400" alt="The pigtail plugged onto the display's pins">

On mine, the wires are soldered to the board and the other end is a balance lead plug that fits right onto the display's pins, so the display unplugs.

## Putting the firmware on it

You need a Windows 10 or 11 PC or a Mac, with Chrome or Edge. Edge is already on every Windows PC. Windows 7 and 8, Safari and phones won't work.

Before you start, close any program that talks to USB gadgets, like Betaflight, ExpressLRS Configurator, Cura or the Arduino IDE. Only one program can use the board at a time.

1. Plug the board into your computer with a USB-C cable. If your Mac asks whether to allow the accessory to connect, click Allow.
2. Open the [installer page](https://balkanbytes.github.io/ESP32-Plane-Radar/) and click Install.
3. A list pops up. Pick the board and click Connect. On Windows it shows up as "USB Serial Device (COM…)" or "USB JTAG/serial debug unit (COM…)", on a Mac as "USB JTAG/serial debug unit". Not sure which one? Unplug the board and watch which one disappears.
4. Click "Install Plane Radar", then Install to confirm. It takes about a minute.
5. Unplug the board and plug it back in.

If the board isn't in the list at all, try another cable (some only charge) or another USB port. Still nothing? Hold the BOOT button on the board while you plug it in, then try again.

Updating later works the same way and keeps your Wi-Fi and settings.

## Setup

1. On your phone, join the Wi-Fi network `PlaneRadar-Setup`. The setup page should pop up. If it doesn't, go to http://192.168.4.1
2. Pick your home Wi-Fi and type the password.
3. For the location, find your house in Google Maps, right-click it (long-press on a phone), click the numbers to copy them and paste them in. Until you do, the radar is centered on Amsterdam.
4. Choose a range and miles or km, then save.

You can change things later at http://plane-radar.local from a phone or computer on the same Wi-Fi. Tapping BOOT steps through the ranges, and holding it for 3 seconds wipes the settings and starts setup over.

## Reading the screen

Each arrow is a plane. Red means under 5,000 ft (the ones you can actually see and hear), green is 5,000 to 18,000 ft and white is above that. Light planes are drawn smaller and heavies bigger, and helicopters get an X. The magenta line points where the plane is going and gets longer the faster it flies. The fading line behind it is the last minute of its track. Dots on the edge are planes just outside the range.

When a plane gets inside the first ring, a card shows the flight, airline, aircraft, route, altitude and distance. A plane declaring an emergency flashes red and white and takes over the card.

Routes come from a free database that's often out of date, so the radar only shows one when it matches where the plane is actually going. Plenty of flights won't have one, and private charter jets (NetJets, Flexjet and similar) never do.

"No ADS-B data" means the board can't get data from adsb.fi, and the reason is shown underneath. If data was coming in and then stops for 3 minutes, the board restarts itself.

## What I changed

Compared to the original:

- Shows where airline flights are coming from and going to, when the free route database has it right
- A card for the closest plane with the airline, aircraft (Boeing 737 MAX 9 instead of B39M), route, altitude and distance
- Plain aircraft names next to each plane (737 MAX 9, Cessna 172, H135)
- Trails, climb and descent arrows, and different symbol sizes for small planes, big jets and helicopters
- Emergencies flash on screen, and military planes get a pink callsign
- Planes colored by altitude
- Labels don't pile on top of each other, and airport labels stay off the runways
- Hanscom Field (KBED) on the map
- Easier setup: paste your location straight from Google or Apple Maps, pick the range from a list, turn features on or off
- More accurate movement between updates
- More reliable: a busy sky doesn't run it low on memory, it tells you when the data stops and why, and it restarts itself if it gets stuck
- Also builds for the Elecrow CrowPanel 2.1" (480x480), but I haven't tried that on real hardware

The technical details, like how routes are checked and how to build from source, are further down.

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
2. Tap **Setup (location, range, display)** to change location, range, units, runways, altitude colors, trails, the flight card or route lookups and save — the Wi‑Fi connection is left alone. **Configure WiFi** has the same fields plus Wi‑Fi, and reconnects on save.

The same portal runs on the setup AP and on the device’s LAN IP while connected to Wi‑Fi. mDNS hostname is `plane-radar` → **plane-radar.local** (`kPortalHostname` in `config.h`). Some clients resolve `.local` slowly; use the IP if needed.

**Custom fields** (stored in NVS):

| Field | Purpose |
|-------|---------|
| **Home location (lat, lon)** | Radar center and ADS-B query position, as one pasted string: Google Maps (`42.50480, -71.19560`, right-click or long-press → click the coordinates) or Apple Maps (`42.5048° N, 71.1956° W`). Invalid text keeps the previous location; that includes a latitude marked E/W, a longitude marked N/S, a minus sign with N or E, and anything that isn't a plain decimal number. Defaults in `config.h` until set |
| **Radar range** | Same presets as the BOOT tap (5 / 10 / 15 / 25 km ring label); handy when the case covers BOOT |
| **Display distances in miles** | Ring scale label in **mi** instead of **km** (e.g. `6mi` vs `10km`) |
| **Show airport runways** | Major-airport runway overlay on the radar (off to hide) |
| **Color aircraft by altitude** | Symbol color by altitude band (see below); off = all red |
| **Show aircraft trails** | Fading track of the last minute behind each aircraft |
| **Show a flight card for the nearest aircraft** | Details card for the closest aircraft inside the first ring, and for any emergency |
| **Look up routes (adsbdb.com)** | Origin and destination airports for airline flights (see *Routes* below) |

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
- Teal runway lines with one ICAO label per airport (e.g. `KJFK`), placed off the runways and off their approach paths: each runway's centerline is extended 8 km (about 4 NM) past both ends, and the label goes in the direction around the airport where it can sit closest while staying a label height clear of all of them (worked out once per range or location change); toggle in the Wi‑Fi setup portal
- Update the embedded list: `python3 scripts/build_large_airports.py`

### Aircraft

- **Inside the outer ring** — heading triangle, magenta speed vector (clipped at the ring), callsign / type / altitude / route tags
- **Aircraft names** — tags show a readable type (`737 MAX 9`, `E175`, `Cessna 172`, `H135`) instead of the ICAO designator (`B39M`, `E75L`, `C172`, `EC35`) for about 200 common types; the flight card shows the full name (`Boeing 737 MAX 9`) for all 2,788 ICAO types. Built by `scripts/build_aircraft_types.py` from tar1090-db's ICAO type list plus the hand-written names in that script
- **Symbol by aircraft category** (from the ADS-B emitter category) — light aircraft (A1, plus gliders and balloons) are drawn at 70% size, small jets and turboprops (A2) at 85%, heavies (A5: 767, 777, A330 and up) at 125%; helicopters (A7) get a dot with a rotor **X**
- **Trails** (portal toggle) — the fixes from the last minute (one per fetch) joined into a line in the symbol's color, fading with age
- **Climb / descent** — a small ▲ or ▼ after the altitude when the vertical rate is 300 ft/min or more
- **Military** (adsb.fi database flag) — callsign in pink instead of white
- **Emergencies** — squawk 7500 / 7600 / 7700 or an ADS-B emergency status (not *lifeguard*): the symbol (or rim dot) flashes red/white with a red ring, the tag starts with `SQ7700`, and the flight card switches to that aircraft with a header such as `7700 EMERGENCY` / `7600 NO RADIO` / `7500 HIJACK`, wherever it is in the fetch area
- **Outside the ring** (still within ADS-B fetch) — small **dot on the screen rim** at the correct bearing (direction cue; not distance-accurate past the ring)
- **Altitude colors** (portal toggle, on by default) — triangle and rim dot are **red** below 5,000 ft (traffic you can usually see), **green** from 5,000 to 17,999 ft, **white** at 18,000 ft and above (cruise). Green and white have equal red and blue, so they look the same on panels that swap R/B
- **Tags** — placed toward the **center**: west (left) → tag on the **right** of the symbol; east (right) → tag on the **left**. A tag that would cover another tag, another aircraft, an airport label, the range label or the flight card moves to the nearest free spot that is still on screen (other side, or up to two lines up/down) and gets a thin grey leader line to its aircraft. If there's no room, the tag is shortened to callsign + altitude, then to the callsign, and in a crowd an aircraft can end up with no tag rather than one printed over another (emergencies always keep theirs). Nearest aircraft are placed first
- **Flight card** (portal toggle) — when an aircraft is inside the **first ring** (a quarter of the outer radius: about 8 km / 5 mi at the 25 km setting), a card on the opposite half of the screen shows its callsign and airline (`UAL1496 United`, `CNS235 PlaneSense`; about 100 operators in `src/data/airlines_data.cpp`), the aircraft's full name (or, when the transponder isn't in the aircraft database, what its ADS-B category says, e.g. `Light aircraft`), the route, altitude with climb/descent arrow, and distance; the aircraft gets a white ring and no tag of its own. The card stays on the same aircraft while it remains near the ring so two close aircraft don't make it flicker

As range decreases (or aircraft approach), targets move inward; beyond-ring dots become full symbols when they cross the outer ring.

### ADS-B

- Source: `https://opendata.adsb.fi/api/v3/`
- Fetch radius: `ui::radar::fetchRadiusKm()` — scales with the active preset to roughly the screen edge (so rim dots have data)
- Poll interval: `kAdsbFetchIntervalMs` (5 s) in `config.h`
- Ground aircraft hidden by default (`kAdsbShowGroundAircraft`)
- The serial log prints the aircraft count, free heap (now, lowest since boot, largest free block) and the fetch task's spare stack after each fetch
- **Memory** (the C3 has ~320 KB, a 57.6 KB frame buffer and needs ~40 KB per TLS session): adsb.fi responses are parsed one aircraft at a time, so a busy sky costs no more heap than a quiet one; route lookups only run when at least 50 KB is free with a 24 KB block, so the ADS-B fetch always gets its TLS session
- Between fetches aircraft are dead-reckoned along their track (east-west scaled by cos(latitude), like the map projection), for at most 30 s past their last fix. If no fetch has succeeded for 60 s, aircraft are cleared and the radar shows **No ADS-B data** with the reason for the last failure (HTTP status, can't connect, timed out) and the free memory at the time, until data returns
- Self-recovery: if fetches have worked since boot and then fail for 3 minutes with Wi-Fi up, the board restarts (`kFetchFailRestartMs`); settings are kept. It doesn't restart if no fetch has worked since boot, so an adsb.fi outage can't cause a reboot loop. TLS handshakes time out after 8 s (the core's default is 120 s)

### Routes

- Source: [adsbdb.com](https://www.adsbdb.com) `https://api.adsbdb.com/v0/callsign/<CALLSIGN>`; the flight route data is the work of David Taylor (Edinburgh) and Jim Mason (Glasgow)
- Only airline-style callsigns are looked up (three letters then a digit: `JBU1234`, `DAL5`); registrations such as `N123AB` have no routes
- On-demand charter and fractional operators are never looked up: their flight numbers don't stand for fixed routes, so a database answer is a guess (adsbdb had Flexjet `LXJ355` as Boston → Teterboro on a day it flew Teterboro → Hanscom). The list (`kOnDemandOperators`): NetJets (`EJA`, `NJE`), Flexjet (`LXJ`), XO (`XOJ`), Jet Linx (`JTL`), Executive Jet Management (`EJM`), VistaJet (`VJT`), PlaneSense / Cobalt Air (`CNS`), Solairus (`TWY`)
- Runs on the ADS-B task in the wait between fetches: up to `kRouteLookupsPerCycle` (3) per cycle, nearest aircraft first, none started more than `kRouteLookupWindowMs` (3 s) into the wait, so the adsb.fi cadence doesn't change. That's at most 36 requests a minute; adsbdb starts rate-limiting at 512. On HTTP 429 lookups pause for 5 minutes
- Every answer is cached per callsign (64 entries, with the airports' coordinates to 0.01° for the checks below) and refreshed after 12 hours; "unknown" and 4xx answers are cached too. A network or 5xx error pauses all lookups for a minute (so an adsbdb outage doesn't slow the radar) and that callsign is retried after 2 minutes
- **Checked against the aircraft, every fetch** — a cached route is shown only while (1) flying from origin to destination via the aircraft's position adds no more than 20% + 100 km to the direct distance, (2) the aircraft isn't flying away from the destination (track within 100° of the bearing to it; checked when it is doing 80 kt or more and the destination is over 80 km away), and (3) it isn't flying back toward the origin (track within 80° of the bearing to it; checked 30+ km from the destination, with the origin 80+ km away), which catches routes stored the wrong way round, e.g. Cape Air `KAP2112` listed as Lebanon → Boston while climbing out of Boston toward Lebanon. This hides most of the stale entries crowd-sourced route databases have: adsbdb has `UAL1496` as Fort Lauderdale → Newark, so over Burlington it shows nothing rather than a wrong route. A departure still turning out on its SID shows its route once it's on course. For multi-stop routes the leg that fits is shown
- **Known limitation** — a stale route that still has the right shape gets through: adsbdb has `RPA5816` as Cleveland → Boston, and an ORD → BOS flight over Burlington fits that geometry. Free route databases (adsbdb, the Virtual Radar Server data behind adsb.lol, hexdb.io) were all stale for the flights checked; live-accurate routes need a flight-tracking API such as FlightAware AeroAPI
- Codes are IATA (`BOS`) when the airport has one, else ICAO (`KBED`)

## CrowPanel 2.1″ version (ESP32-S3, 480×480)

I don't have a CrowPanel, so this port has only been built and rendered on a PC, never run on the real board.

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
3. Flash `.pio/build/crowpanel21/firmware.factory.bin` from your own build at **0x0** with [esptool-js](https://espressif.github.io/esptool-js/) in Chrome/Edge.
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

## Build

```bash
pio run -t upload
pio device monitor
```

- PlatformIO env: **`supermini`**, on the [pioarduino](https://github.com/pioarduino/platform-espressif32) platform (Arduino-ESP32 3.3.13), which PlatformIO downloads automatically
- Serial: **115200** baud
- USB CDC on boot enabled in `platformio.ini` for the Super Mini

### Web-flashable release image

Prebuilt files are in `docs/firmware`. `plane-radar-c3-full.bin` goes at **0x0** and wipes Wi-Fi and settings; `plane-radar-c3-update.bin` goes at **0x10000** and keeps them. The installer page (`docs/index.html`, [ESP Web Tools](https://github.com/esphome/esp-web-tools), served by GitHub Pages from `docs/`) writes the bootloader, partition table, `boot_app0` and app as separate parts, so it leaves the settings area alone.

To make your own:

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

## Credits

- Original project by MatixYo: [ESP32-Plane-Radar](https://github.com/MatixYo/ESP32-Plane-Radar), MIT license
- Aircraft positions from [adsb.fi](https://adsb.fi), free for personal, non-commercial use
- Routes from [adsbdb.com](https://www.adsbdb.com). The route data is by David Taylor and Jim Mason
- Aircraft type names from the ICAO type designator list (Doc 8643), via [tar1090-db](https://github.com/wiedehopf/tar1090-db)
- Airports and runways from [OurAirports](https://ourairports.com) (public domain)
- Noto Sans font, under the SIL Open Font License (`data/OFL.txt`)
- Libraries: [LovyanGFX](https://github.com/lovyan03/LovyanGFX), [WiFiManager](https://github.com/tzapu/WiFiManager), [ArduinoJson](https://github.com/bblanchon/ArduinoJson), and [GFX Library for Arduino](https://github.com/moononournation/Arduino_GFX) 1.6.7 for the CrowPanel panel
