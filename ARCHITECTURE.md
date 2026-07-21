# Architecture — Composite USB Device (PIC32MZ)

> Status: **design + code-complete, pre-hardware**. This document is the
> source of truth for structure and decisions. Anything marked CROSS-CHECK
> must be verified against MCC-generated code / the real board during the
> first build.

## Target

- **MCU**: PIC32MZ2048EFM144 (Curiosity PIC32MZ EF 2.0, board DM320209)
- **Codec**: WM8904 daughterboard on the X32 header — control over I2C,
  audio data over I2S; MCLK from REFCLKO
- **USB**: on-chip HS-capable device controller, **forced Full-Speed** (see
  Decisions)
- **Toolchain**: MPLAB X + XC32 + Harmony 3 (csp / core / usb / audio / bsp)

## Module map

All application logic lives in `firmware/src/app/`. Harmony-generated files
are never edited except the two documented hook points in
`docs/MCC_SETUP.md`.

| Module | Responsibility |
|---|---|
| `app.c/h` | Top-level state machine: init → load config → USB open/attach → run; dispatches to submodules |
| `usb_descriptors.c/h` | **Single table-driven descriptor module.** Device/config/string descriptors, both HID report descriptors, Harmony function-registration table. Personality selected here at boot, before attach |
| `app_hid.c/h` | HID event handling; builds keyboard or gamepad input reports from button edges |
| `app_button.c/h` | Debounced GPIO button (SW1), press/release edge events, no repeat |
| `app_audio.c/h` | UAC1 streaming: iso OUT reads → ring of 1 ms buffers → WM8904 writes; mute/volume control requests |
| `app_msd.c/h` | MSD glue; owns the flash-backed media region holding the utility volume |
| `app_config_store.c/h` | NVM config page: versioned struct + CRC32; load with defaults on corruption; save via page-erase + row-program |
| `app_mode_switch.c/h` | Detects `MODE.CFG` written by the host utility (raw sector scan of the MSD region), validates, persists, triggers reset |
| `app_reset.c/h` | SYSKEY-unlocked software reset (RSWRST) |
| `app_debug.c/h` | UART debug logging (PKoB4 virtual COM port) |
| `firmware/msd_image/msd_image.c` | Generated FAT12 image placed at a fixed flash address (build artifact of `tools/make_msd_image.py`) |

## USB configuration (single configuration, 4 interfaces)

Interface and endpoint numbers are **identical in both HID personalities**;
only the HID report descriptor and the device identity fields differ.

| # | Interface | Endpoints |
|---|---|---|
| 0 | Audio Control (UAC1) | none |
| 1 | Audio Streaming, alt 0 (idle) / alt 1 (48 kHz 16-bit stereo) | EP1 OUT iso, 192 B, 1 ms |
| 2 | Mass Storage (BOT, SCSI transparent) | EP2 OUT bulk 64 B, EP2 IN bulk 64 B |
| 3 | HID (keyboard **or** gamepad) | EP3 IN interrupt, 8 B, 10 ms |

An Interface Association Descriptor groups interfaces 0–1 (required for
audio inside a composite on Windows). Total config descriptor length:
167 bytes.

- Keyboard personality: standard 63-byte boot-keyboard report descriptor,
  8-byte input report, 1-byte LED output report (via control pipe).
- Gamepad personality: 32-byte report descriptor, 1 button + 7 pad bits,
  1-byte input report.

## Identity / driver-caching mitigation (Decision — flagged per ground rules)

**Chosen: distinct PID per personality.** Windows caches driver bindings per
VID/PID; swapping HID report descriptors under one identity risks a wedged
enumeration. Keyboard mode = PID `0xEF70`, gamepad mode = PID `0xEF71`
under VID `0x04D8` (Microchip development VID — **CROSS-CHECK: replace with
your own VID/PID before distributing hardware**). bcdDevice and the serial
string are constant; only the PID changes with the mode.

## Flash memory map (2 MB program flash, KSEG0 base 0x9D000000)

| Region | Address | Size | Notes |
|---|---|---|---|
| Application | 0x9D000000 | grows upward | code + const |
| MSD volume | 0x9D180000 | 256 KB (512 sectors × 512 B) | FAT12 image, fixed via `__attribute__((address))`; host-writable through MSD only |
| — guard gap — | 0x9D1C0000 | 240 KB | unused, keeps volume growth away from config |
| Config page | 0x9D1FC000 | 16 KB (one erase page) | mode flag + key config, versioned + CRC32 |

The config page is **outside the MSD volume**: no host-writable path can
touch it. The only way it changes is the validated mode-switch flow.
NVM geometry: 16 KB erase page, 2 KB program row. Config reads go through
the KSEG1 (uncached) alias to avoid stale cache after programming.

## Mode-switch flow (utility signaling mechanism — defined here, no prior art existed)

1. Host runs `modeswitch.py` from the MSD volume; it writes `MODE.CFG`
   (binary: magic `PCM1`, version, mode, key, modifiers, **generation
   counter**, CRC32) to the volume root.
2. Firmware polls every 250 ms while configured: scans the 512 sectors of the
   MSD flash region for the magic at a sector boundary (filesystem-agnostic —
   no FAT parsing, works wherever the OS places the file).
3. Valid CRC + `generation` differs from the stored one → write the new
   config to the NVM page → verify → `USB_DEVICE_Detach()` → 100 ms drain →
   software reset.
4. Boot: config loaded before USB attach; descriptors for the selected
   personality are installed; device enumerates with the mode's PID.

The generation counter is why the file can stay on the volume: firmware acts
only when it sees a generation it hasn't already persisted, so there is no
need to delete `MODE.CFG` (which would require FAT manipulation).

## Audio path

Host iso OUT (48 samples/ms, 192 B) → `USB_DEVICE_AUDIO_Read` into a ring of
eight 192-byte buffers → each completed buffer is queued to the WM8904
driver (I2S, DMA underneath) → codec. Buffer bookkeeping only in event
context; no processing in ISRs. Alt-setting 1 starts the pipeline (pre-fills
2 buffers before starting codec writes); alt 0 stops and mutes. Clock
domains are nominally synchronous (no feedback endpoint — see Limitations).
Mute/volume: UAC1 SET_CUR on the Feature Unit → WM8904 driver calls.

## Defaults & error policy

- Default personality: **keyboard**, key 'a', no modifiers.
- Corrupt/blank config page → defaults, log on UART, normal boot. Never a
  boot failure.
- Any function-driver init failure → UART log + reset to defaults
  (degraded enumeration is not acceptable).
- Every NVM write is read-back verified and CRC-checked.

## Known limitations / future work

- **No iso feedback endpoint**: codec clock (REFCLKO from system PLL) vs.
  host SOF will drift; the ring absorbs jitter and the stream soft-resyncs
  (re-primes) on under/overrun. If audible artifacts appear over long
  playback, add an async feedback EP (documented in `app_audio.c`).
- Full-Speed only: MSD tops out ≈1 MB/s. Acceptable for the utility volume.
- Playback only; no record path.

## Budgets (estimates — refresh after first real build)

- Flash: app+framework ≈ 300–400 KB, MSD image 256 KB, config 16 KB → well
  under 2 MB.
- RAM: audio ring 1.5 KB + USB/Harmony pools (MCC-config, ≈ 40–60 KB
  including MSD sector buffers) → well under 512 KB.

## CROSS-CHECK list (open items requiring hardware / MCC truth)

1. Exact Harmony struct field names for MSD function init (compare against
   an MCC-generated `msd_basic` project) — `app_msd.c`.
2. PKoB4 virtual-COM UART instance on Curiosity 2.0 (`app_debug.h`,
   one `#define`).
3. WM8904 daughterboard I2C/I2S instances as assigned by the BSP template
   in MCC (`docs/MCC_SETUP.md` step 6).
4. VID/PID for distribution.
