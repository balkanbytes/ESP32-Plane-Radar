# 3D printed case

A four-part snap-together case for the ESP32-C3 Super Mini and 1.28" round display. No screws or glue.

![Render of the finished case with sample traffic on the screen](../docs/case/hero.jpg)

The snap-on front worked on the previous print. This slimmer version hasn't been printed yet.

## Print it

Open `plane-radar-case-P2S.3mf` for all four parts, laid out for a Bambu P2S. For another printer, use the files in `stl/`. The `step/` files are for editing.

- PLA, 0.16 mm layers, 4 walls
- Infill 100% for the bezel and button, 40% for the body and base
- Supports off, with a brim on the body

It takes about 22 g of filament.

## Put it together

![Exploded view with the bezel, display, body, BOOT button, ESP32-C3, balance lead and base labeled](../docs/case/exploded.jpg)

This case is built around the 6S balance lead shown in the [main guide](../README.md#1-wire-the-display). Test the radar before you close it up.

1. Drop the BOOT button into the body from below.
2. Set the display in the bezel and plug the balance lead into the display through the opening in the body.
3. Hold the bezel about 2 mm high, press it flat against the body, then slide it down until both sides click.
4. Set the ESP32 on the base with USB-C facing the back. Tuck the longer wires toward the screen.
5. Hook the back of the base into the body and press the front closed.

To take the front off, push one side tooth in with a pen tip and nudge that side up. Do the same on the other side, then slide the bezel up. The base comes off with a small flat screwdriver in the front slot.

## Credit

I drew these parts from scratch. The idea came from [MatixYo's original case](https://makerworld.com/en/models/2872376-esp32-plane-radar-live-ads-b-on-a-round-display).
