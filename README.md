# Plane Radar

![Plane Radar in a black snap-together case, with a United 737 on the round screen](docs/case/hero.jpg)

*A render of my snap-together case with sample traffic on the screen.*

I built [MatixYo’s Plane Radar](https://github.com/MatixYo/ESP32-Plane-Radar) and started tinkering with the firmware. I wanted Hanscom Field (KBED) on the map, and I wanted to know what just flew over the house without looking up codes like `B39M`.

The whole thing is an ESP32-C3 and a 1.28" round screen. It gets nearby aircraft positions from [adsb.fi](https://adsb.fi) over Wi-Fi about every five seconds. You don’t need an ADS-B receiver.

![Three radar views showing traffic near Hanscom, a United 737 passing half a mile away, and an emergency squawk](docs/c3-screens.png)

*Sample traffic drawn by the firmware. In the middle, United 1496 is half a mile away at 4,200 ft.*

**[Install firmware](https://balkanbytes.github.io/ESP32-Plane-Radar/)** · Use Chrome or Edge on a computer. Installing erases your saved settings.

## What I changed

MatixYo designed the hardware and the original case and wrote the original firmware. Here’s what I added to my version.

- A flight card for the closest plane inside the first ring. It shows the airline, aircraft, altitude, distance and route when available. That `B39M` is a Boeing 737 MAX 9.
- A minute of flight history so you can see a turn onto final, plus climb and descent arrows.
- Different symbols for light aircraft, heavies and helicopters. Aircraft are color coded by altitude. Military callsigns show up in pink and emergencies flash red and white.
- Smaller airfields on the map. The original only draws major airports like Logan. Mine adds Hanscom Field (KBED) with its runways, and you can add your own field with a rebuild (see the [firmware notes](TECHNICAL.md#range-and-display)).
- Less overlap between labels and a setup page where you can paste coordinates from Maps and turn individual features on or off.
- A radar sweep, the classic turning beam. Turn it off on the setup page if you'd rather not have it.
- A second Wi-Fi network with its own location, so you can run it off a phone hotspot at the field. See [Taking it to the field](#taking-it-to-the-field).

I also changed how the board tracks aircraft between updates, handles a busy sky and recovers when the feed drops. [Firmware notes and source build](TECHNICAL.md)

[Parts](#parts-for-one-radar) · [Case](#3d-printed-case) · [Wiring](#1-wire-the-display) · [Install](#2-install-the-firmware) · [Setup](#3-set-your-location-and-wi-fi) · [Troubleshooting](#if-something-looks-wrong)

## Parts for one radar

- One [ESP32-C3 Super Mini](https://www.amazon.com/Teyleten-Robot-Development-Supermini-Bluetooth/dp/B0D47G24W3) with USB-C
- One [1.28" round display](https://www.amazon.com/Teyleten-Robot-Display-Interface-240x240/dp/B0B7TFRNN1). Look for **GC9A01, 240 × 240, SPI, 7 pins**.
- Seven short wires or a spare 6S balance lead, a soldering iron and solder
- A USB-C **data** cable for the install and a USB phone charger to power it afterward
- Optional 3D printed case: [the original](https://makerworld.com/en/models/2872376-esp32-plane-radar-live-ads-b-on-a-round-display#profileId-3207083), the [radar station remix](https://makerworld.com/en/models/2898321) or [my slim snap-together version](enclosure/README.md)

Both Amazon links are for three-packs. Split them with two friends and you each have a board and a screen.

You’ll also need a Windows 10 or 11 PC or a Mac with Chrome or Edge (Edge comes with Windows), a phone for setup and 2.4 GHz Wi-Fi with internet access. There’s nothing to compile.

## 3D printed case

<img src="docs/case/assembly.gif" width="420" alt="Animation of the case coming together: the screen goes into the bezel, the bezel slides down onto the body, then the button and base go in from below" />

My version is four printed parts that snap together with no screws or glue. It's sized for the 6S balance lead below. This revision hasn't been printed yet.

**[Print files and assembly steps](enclosure/README.md)**

## 1. Wire the display

I used a spare **6S balance lead**. It has seven wires and the plug fits the display, so I only had to solder the board end. You can also solder individual wires at both ends.

<img src="docs/photos/wiring-top.jpg" width="400" alt="Loose end of a seven-wire balance lead soldered to the ESP32-C3, beside the labeled display pins" /> <img src="docs/photos/wiring-side.jpg" width="400" alt="Balance plug fitted over all seven display pins" />

**Unplug USB before soldering.** The table follows the display pins from left to right in the first photo. Go by the labels if yours are in a different order.

| Display | ESP32-C3 Super Mini |
|---------|---------------------|
| VCC     | 3.3 (3V3)           |
| GND     | G (GND)             |
| SCL     | 4                   |
| SDA     | 3                   |
| DC      | 10                  |
| CS      | 1                   |
| RST     | 0                   |

Use the numbers printed on the board. Check **VCC goes to 3.3 V** and **GND goes to G**. Look for solder bridging adjacent pins. Leave the case open for now.

## 2. Install the firmware

**The web installer erases the board.** If you’re updating a radar, copy your coordinates and note your settings first. You’ll need to set up Wi-Fi again.

1.  Close anything using the board’s USB port, such as Betaflight, ExpressLRS Configurator or the Arduino IDE.
2.  Plug the ESP32 into a Windows 10 or 11 PC or a Mac (on a Mac, click **Allow** if it asks about the accessory). Open the [Plane Radar installer](https://balkanbytes.github.io/ESP32-Plane-Radar/) in Chrome or Edge and click **Install**.
3.  Select the board and click **Connect**. Look for **USB JTAG/serial debug unit** or **USB Serial Device (COM…)**. If in doubt, unplug it and see which port disappears. Reconnect and choose that port.
4.  Click **Install Plane Radar**, then **Install**. Wait for **Installation complete!**
5.  Unplug the board and plug it back in with no buttons pressed. Look for the yellow **Wi-Fi setup** screen.

If the board never appears, try a different data cable and USB port. If it still won’t connect, unplug it, hold **BOOT** while plugging it back in, then release **BOOT** and try the installer again.

## 3. Set your location and Wi-Fi

1.  **Copy your coordinates first**, while your phone still has internet. In Google Maps, press and hold your spot to drop a pin, then copy the latitude and longitude. Apple Maps coordinates work too.
2.  Join **PlaneRadar-Setup** in your phone’s Wi-Fi settings. Stay connected even if the phone says there’s no internet. If the setup page doesn’t open, go to http://192.168.4.1.
3.  Tap **Configure WiFi**, select your 2.4 GHz network and enter its password.
4.  Replace the numbers in **Home location (lat, lon)** with the pair you copied. Around Boston they’ll look something like `42.50, -71.20`. Keep the minus sign. The board sends this location to adsb.fi, so a nearby intersection is fine.
5.  Start with **10 km / 6 mi**. For miles, check **Display distances in miles**. Tap **Save**.

Look for a white dot at the center of the radar. That’s the location you entered.

Before closing up the case, tap **BOOT** once and watch the range change. Unplug USB, fit the screen with north at the top, and check that the wires clear the case and the USB plug fits. Use a phone charger for power.

## Reading the screen

At **6 mi**, the four rings are roughly 2, 4, 6 and 8 miles out. The number labels the third ring. A dot on the rim points toward a plane farther out.

The magenta line points ahead. The faster the plane, the longer the line. The fading trail is behind it. ▲ or ▼ next to the altitude means climbing or descending.

With altitude colors on, **red** means below 5,000 ft or altitude unknown, **green** means 5,000 to 17,999 ft and **white** means 18,000 ft or higher.

Routes come from [adsbdb](https://www.adsbdb.com). The firmware checks the route against the plane’s position and track, but a wrong route can still look plausible. It skips route lookups for tail numbers and operators like NetJets and Flexjet, whose flight numbers don’t follow fixed routes.

The feed can lag or miss aircraft entirely. **Don’t use this to decide it’s clear to fly at the field.**

## Changing settings

From a phone or computer back on the same Wi-Fi as the radar, open http://plane-radar.local and tap **Setup (location, range, display)**. You can do this even if the case covers the button. Use **Configure WiFi** to change networks.

- **Tap BOOT** to cycle through 3, 6, 9 and 16 mi (5, 10, 15 and 25 km).
- **Hold BOOT for three seconds while the radar is running** to clear Wi-Fi, location and display preferences and restart setup.

## Taking it to the field

The radar can remember a second network, like your phone's hotspot, with its own location. At home it joins your home Wi-Fi and centers on your house. At the field it doesn't find your home Wi-Fi, so it joins the hotspot and centers on the field.

1. Turn on your phone's hotspot. On an iPhone, turn on **Maximize Compatibility** in Settings > Personal Hotspot. The radar only uses 2.4 GHz. On Android, set the hotspot band to 2.4 GHz.
2. Open http://plane-radar.local and tap **Configure WiFi**. Leave **SSID** and **Password** at the top empty so your home Wi-Fi stays as it is.
3. Under **Second network**, pick your hotspot from the dropdown, or type its name exactly as your phone shows it if it isn't listed. Enter the hotspot password and paste the field's coordinates. Tap **Save**.
4. At the field, turn on the hotspot first, then plug in the radar. Keep the hotspot screen open on an iPhone until the radar connects.

If the network it's on goes away, the radar switches to the other one and re-centers. It won't leave a network that still works, so if both are around, unplugging it and plugging it back in picks home. To remove the second network, clear its name and save. Holding BOOT for three seconds clears it too.

## If something looks wrong

| What you see                     | What to check                                                                                                                                                             |
|----------------------------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| Blank display after installation | Check for `PlaneRadar-Setup` on your phone. If it’s there, the board is running. Unplug USB and recheck the display wiring, especially SCL and SDA.                       |
| Traffic over Amsterdam           | That’s the default location. Open Setup and check that both coordinates saved. Invalid entries leave the old location in place.                                           |
| Rings but no planes              | Try the widest range. Aircraft on the ground are hidden.                                                                                                                  |
| **No ADS-B data**                | Read the message underneath and check that your Wi-Fi has internet. If a working feed stops for three minutes while Wi-Fi stays connected, the board restarts on its own. |
| `plane-radar.local` won’t open   | Check that you’re on the same network, then try the radar’s IP address from your router’s connected devices list.                                                         |

[Source build, firmware files and data credits](TECHNICAL.md)

