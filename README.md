# Phone-Code — Composite USB Device (PIC32MZ)

A composite USB device for the **Microchip Curiosity PIC32MZ EF 2.0** board
(PIC32MZ2048EFM144) with the **WM8904 audio daughterboard**:

| Function | What it does |
|---|---|
| **USB Audio** (UAC1) | Portable sound card — 48 kHz / 16-bit stereo playback through the WM8904 codec |
| **Mass Storage** | A small USB drive backed by internal flash, holding the mode-switch utility |
| **HID (switchable)** | Either a one-key **keyboard** (configurable key + modifiers) or a one-button **game controller** |

Audio + Mass Storage always enumerate. The HID personality (keyboard vs.
gamepad) is chosen with the utility stored on the USB drive; the choice is
saved to flash and the device reboots itself into the new personality.

## Repository layout

```
firmware/src/app/     All application source (drop into a Harmony project — see docs/MCC_SETUP.md)
firmware/msd_image/   Generated FAT12 disk image for the mass-storage volume
host-utility/         modeswitch.py — the utility users run from the USB drive
tools/                make_msd_image.py — builds the FAT12 image + C array from host-utility/
docs/MCC_SETUP.md     Exact MPLAB X / MCC (Harmony 3) steps to generate the framework project
docs/TESTING.md       Hardware test checklists per milestone, with expected results
ARCHITECTURE.md       Design: modules, USB descriptors, flash memory map, decisions
```

## Building

1. Follow **docs/MCC_SETUP.md** to create the MPLAB X project and generate the
   Harmony framework (MPLAB X ≥ v6.20, XC32 ≥ v4.35, Harmony 3).
2. Replace the generated `app.c` / `app.h` with the files in `firmware/src/app/`
   and add the rest of that folder to the project.
3. Run `python3 tools/make_msd_image.py` once to (re)generate
   `firmware/msd_image/msd_image.c` from the files in `host-utility/`.
4. Build and flash from MPLAB X.

## Using the device

1. Plug it in. It shows up as a sound card, a small USB drive, and (by default)
   a keyboard.
2. Open the USB drive and run `modeswitch.py` (needs Python 3 on the host):
   - `python3 modeswitch.py keyboard --key a --mods ctrl,shift`
   - `python3 modeswitch.py gamepad`
3. The utility writes `MODE.CFG` to the drive. Within a second or two the
   device saves the setting, disconnects, and reconnects in the new mode.
4. Press the **SW1** button on the board: in keyboard mode it types the
   configured key; in gamepad mode it presses button 1 (visible in
   `joy.cpl` on Windows or `evtest` on Linux).

The setting survives power cycles. A corrupt or blank setting falls back to
keyboard mode ('a', no modifiers) — the device never fails to boot over it.

## Status

Firmware is written and code-complete but **not yet compiled or tested on
hardware** — this repo was produced without access to the physical board or
the XC32 toolchain. Expect a compile-fix pass in MPLAB X (cross-check notes
are marked `CROSS-CHECK` in the sources) followed by the test plan in
`docs/TESTING.md`.
