# ESP32-C3 firmware notes

[Back to the build guide](README.md)

## Build from source

From the project directory with PlatformIO installed, run the first command to compile. The second writes the firmware to the connected board. The third opens the serial log at 115200 baud.

``` sh
pio run -e supermini
pio run -e supermini -t upload
pio device monitor -e supermini
```

Close the serial monitor before uploading again. The [PlatformIO configuration](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/platformio.ini) pins pioarduino 55.03.313 (Arduino-ESP32 3.3.13) and the library versions. USB CDC is enabled at boot. The Super Mini uses 4 MB of flash and a [single app partition](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/partitions/plane_radar.csv).

To make one image with the bootloader, partition table and app, run `pio run -e supermini -t merge` after building. The result is `.pio/build/supermini/firmware-merged.bin`. The [merge script](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/scripts/merge-firmware.sh) also builds and packages the image as `release/plane-radar-merged.bin`.

## Prebuilt files

Check the [SHA-256 sums](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/docs/firmware/SHA256SUMS.txt) against the files you download.

| File                                                                                                                            | Flash address | Use                                                                                   |
|---------------------------------------------------------------------------------------------------------------------------------|---------------|---------------------------------------------------------------------------------------|
| [plane-radar-c3-full.bin](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/docs/firmware/plane-radar-c3-full.bin)     | `0x0`         | Full install. Overwrites saved settings.                                              |
| [plane-radar-c3-update.bin](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/docs/firmware/plane-radar-c3-update.bin) | `0x10000`     | App only. Requires the matching bootloader and partition layout already on the board. |

Writing **only** the app at `0x10000` without a full erase leaves the settings partition at `0x9000` through `0xDFFF` untouched. The [web installer](https://balkanbytes.github.io/ESP32-Plane-Radar/) erases the whole flash and writes `plane-radar-c3-full.bin`, so it always starts from a clean board.

The [build workflow](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/.github/workflows/build.yml) produces the `plane-radar-supermini` artifact. The [release workflow](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/.github/workflows/release.yml) builds a merged image and checksum for tags starting with `v`. These workflows don’t refresh the files used by the web installer.

## Configuration

| File                                                                                                                  | What to change                                                                                                                   |
|-----------------------------------------------------------------------------------------------------------------------|----------------------------------------------------------------------------------------------------------------------------------|
| [include/config.h](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/include/config.h)                       | Display pins and color order, Wi-Fi timing and hostname, default coordinates, button timing, polling interval and ground traffic |
| [include/ui/radar_range.h](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/include/ui/radar_range.h)       | Range presets and display options                                                                                                |
| [include/ui/radar_theme.h](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/include/ui/radar_theme.h)       | Screen geometry, text, altitude bands and symbol colors                                                                          |
| [src/services/wifi_setup.cpp](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/src/services/wifi_setup.cpp) | Setup form, network connection and reset behavior                                                                                |
| [src/ui/radar_display.cpp](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/src/ui/radar_display.cpp)       | Aircraft symbols, trails, labels and flight card                                                                                 |

The setup page saves changes on the board. A short press of BOOT (GPIO 9) changes and saves the range. A three-second press while running clears Wi-Fi, location, units and display options. Holding BOOT as power comes on puts the C3 in download mode.

## Range and display

The third ring carries the range label. The miles setting rounds the label to the nearest mile. It doesn’t rescale the map.

| Label                  | First ring      | Outer ring        |
|------------------------|-----------------|-------------------|
| 5 km / 3 mi            | 1.7 km / 1.0 mi | 6.7 km / 4.1 mi   |
| 10 km / 6 mi (default) | 3.3 km / 2.1 mi | 13.3 km / 8.3 mi  |
| 15 km / 9 mi           | 5.0 km / 3.1 mi | 20.0 km / 12.4 mi |
| 25 km / 16 mi          | 8.3 km / 5.2 mi | 33.3 km / 20.7 mi |

The nearest aircraft inside the first ring gets the card. It keeps the card until it moves about 15% beyond that ring, so two close aircraft won’t keep swapping places. An emergency takes priority anywhere in the area the board queries. The firmware checks squawks 7500, 7600 and 7700 and reported emergency status, excluding lifeguard flights.

Climb and descent arrows appear at 300 ft/min or more. Labels go to nearby aircraft first. The firmware tries other positions and shorter labels before dropping one in a crowd. A gray line connects a displaced label to its aircraft.

The runway overlay includes large airports plus Hanscom. To add another field, edit `EXTRA_IDENTS` in [scripts/build_large_airports.py](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/scripts/build_large_airports.py), run `python3 scripts/build_large_airports.py` and rebuild. The [aircraft type script](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/scripts/build_aircraft_types.py) generates the type names. [Airline names](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/src/data/airlines_data.cpp) are maintained separately.

## Traffic and route lookups

[The ADS-B client](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/src/services/adsb_client.cpp) requests traffic around the saved coordinates, out to the screen edge. It parses one aircraft at a time and keeps up to 64. The display redraws about four times per second, estimating positions from speed and track for up to 30 seconds after an update.

After a minute without a fresh fix from a previously working feed, the display clears the aircraft and shows the last error. After three minutes of failed requests with Wi-Fi up, the board restarts. It only does this if at least one request succeeded since boot. The serial log includes aircraft count, free memory, largest free block and remaining stack space.

[Route lookups](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/src/services/flight_routes.cpp) use airline-style callsigns such as `JBU1022`. The firmware skips registrations and the operator prefixes `EJA`, `NJE`, `LXJ`, `XOJ`, `JTL`, `EJM`, `VJT`, `CNS` and `TWY`. It checks up to three callsigns between position requests, nearest first, and caches results for 12 hours. A rate limit pauses lookups for five minutes. Network and server errors pause them for one minute.

Each position update runs three checks on a proposed route.

1.  Flying via the aircraft’s present position must fit within 120% of the direct distance plus 100 km.
2.  At 80 knots or more, with at least 80 km to go, track must be within 100° of the bearing to the destination.
3.  At 80 knots or more, at least 30 km from the destination and 80 km from the origin, the aircraft shouldn’t be heading back toward the origin.

These checks catch reversed routes but can’t distinguish all arrivals. For example, a Chicago to Boston flight over Burlington could also fit a stale Cleveland to Boston entry. That’s how a plausible route can still be wrong.

## Second network

The home network is the one WiFiManager saves in the Wi-Fi driver's flash. The [second network](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/src/services/second_network.cpp) (name, password and an optional location) lives in its own NVS namespace, `wifi2`.

At boot, with both saved, the radar scans once and then alternates between the two networks, three rounds of one 10-second try each. Home goes first unless the scan didn't see it, or saw it weaker than -75 dBm while the second network was stronger (the driveway case). A try ends early once the driver reports the network missing or the password refused, so a home network that's gone, blocked or out of range only costs one try before the hotspot gets its turn. A network the scan missed still gets tried, because an iPhone hotspot doesn't always answer scans. With only a home network saved, boot works as before: three 15-second tries. On the second network the driver keeps its settings in RAM only (`esp_wifi_set_storage(WIFI_STORAGE_RAM)`), so the core's auto-reconnect can't write the hotspot over the home network in flash. The radar centers on the second network's location while it's on it. When the connection drops, it makes the same choice again (scan, then alternate), so it falls back to whichever saved network is around and re-centers. The home credentials used for that come from a copy read out of flash at boot, because while on the hotspot the driver's own config holds the hotspot. It doesn't switch away from a network that still works. Saving a new home network from Configure WiFi while on the hotspot switches storage back to flash first.

The rules (field parsing, which network to try first, HTML escaping) are in [`second_network_rules.cpp`](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/src/services/second_network_rules.cpp), which has no Arduino dependencies.

## CrowPanel 2.1"

The same code also builds for the Elecrow CrowPanel 2.1" (ESP32-S3, 480×480) with `pio run -e crowpanel21`. I don't have one, so it has only been built and rendered on a PC, never run on the real board. Its settings are in the CrowPanel section of `include/config.h`.

## Credits

- [MatixYo’s ESP32 Plane Radar](https://github.com/MatixYo/ESP32-Plane-Radar), original design and firmware, [MIT license](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/LICENSE)
- [adsb.fi](https://adsb.fi) for aircraft positions and [adsbdb](https://www.adsbdb.com) for routes, with route data by David Taylor and Jim Mason
- ICAO Doc 8643 aircraft types via [tar1090-db](https://github.com/wiedehopf/tar1090-db) and public domain runway data from [OurAirports](https://ourairports.com)
- Noto Sans under the [SIL Open Font License](https://github.com/balkanbytes/ESP32-Plane-Radar/blob/main/data/OFL.txt)
- [LovyanGFX](https://github.com/lovyan03/LovyanGFX), [WiFiManager](https://github.com/tzapu/WiFiManager), [ArduinoJson](https://github.com/bblanchon/ArduinoJson) and [ESP Web Tools](https://github.com/esphome/esp-web-tools)

