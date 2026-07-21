# Hardware test plan

Run these in order after each milestone build. Every test lists the
expected result and the failure signature to report back.

## T1 — Enumeration (composite skeleton)

1. Flash, connect the target USB (micro-B **device** port, not the debug port).
2. Windows: USBView / Device Manager. Linux: `lsusb -v -d 04d8:`.

- **Expected**: one device, VID 04D8 PID EF70, 4 interfaces: Audio Control,
  Audio Streaming, Mass Storage, HID. Config descriptor total length 167.
- **Fail sigs**: "Device Descriptor Request Failed" → attach/clock issue,
  check UART log for `USB: configured`. Missing interface → function
  registration table order/endpoint clash; UART prints each function init.

## T2 — Mass storage

1. Volume `PHONECODE` mounts; contains `README.TXT`, `MODESW.PY`.
2. Copy a small file to it, unplug/replug, file persists.

- **Fail sigs**: mounts but empty/RAW → msd_image not linked at 0x9D180000
  (check map file). Write errors → NVM geometry mismatch in DRV_MEMORY config.

## T3 — Keyboard mode (default)

1. Focus a text editor, press SW1 briefly.
- **Expected**: one 'a' per press (no repeat), regardless of hold time.
- **Fail sigs**: repeats → debounce/edge bug; nothing → check UART for
  `HID: report sent`, and that boot didn't fall back (`CFG: defaults`).

## T4 — Mode switch to gamepad

1. From the mounted volume: `python3 MODESW.PY gamepad`.
2. Within ~2 s device disconnects and reconnects.
- **Expected**: re-enumerates as PID EF71; `joy.cpl` (Windows) / `evtest`
  (Linux) shows 1 button; SW1 press/release = button 1.
- **Fail sigs**: no disconnect → UART should show `MODE: found gen N`;
  absent → sector scan missed the file (report OS + filesystem details).
  Reconnects still as keyboard → NVM save failed (`CFG: save ERR` on UART).

## T5 — Switch soak

1. Switch keyboard↔gamepad 10× each direction, on Windows **and** Linux.
- **Expected**: correct personality every time, no "Unknown device", no
  driver-cache wedge (distinct PIDs should prevent it).
- On any wedge: note OS, direction, and whether a replug fixes it.

## T6 — Audio

1. Select the device as sound output; play a 1 kHz sine, then music,
   ≥ 10 min.
- **Expected**: clean output at 48 kHz, volume/mute from the OS work.
- **Fail sigs**: silence but enumerated → codec I2C init (UART:
  `AUD: codec open ERR`); periodic click ≈ every few s → clock drift
  resync, report the interval (feeds the feedback-EP decision);
  distorted/wrong pitch → REFCLK not 12.288 MHz.

## T7 — Integration stress

1. Start audio playback; copy a 10 MB file to the volume; press SW1
   repeatedly during the copy.
- **Expected**: audio stays clean (short dropout during heavy NVM writes is
  possible — report if audible), copy completes, keys register.

## T8 — Config robustness

1. With a debugger/IPE, erase page 0x9D1FC000. Boot.
- **Expected**: boots keyboard-'a', UART `CFG: defaults (blank)`. No hang.

Report all results against this checklist; UART log excerpts are the most
useful single artifact.
