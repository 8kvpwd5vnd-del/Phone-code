# MCC / Harmony 3 project setup

The application code in `firmware/src/app/` sits on top of a Harmony 3
framework project that you generate once with MCC. Follow these steps
exactly; afterwards the only generated files you touch are the two hook
points in step 9.

## 0. Versions

- MPLAB X v6.20 or newer, XC32 v4.35 or newer
- MCC with Harmony content: `csp`, `core`, `usb`, `audio`, `bsp` (latest
  released versions of each; record the versions you actually used in
  ARCHITECTURE.md under Budgets)

## 1. Project

1. MPLAB X → New Project → 32-bit MCC Harmony Project.
2. Device: **PIC32MZ2048EFM144**. Project name/location: this repo,
   `firmware/` folder (so `firmware/src/` is the Harmony source root).

## 2. Board support

3. In MCC Content Manager load the **PIC32MZ EF Curiosity 2.0 BSP**.
   Apply the BSP template. This sets clocks (200 MHz system, USB PLL) and
   board pins.

## 3. USB stack

4. Add **USB Device Layer** (Device Stack). Under the USB High Speed Driver
   set **Operation Speed = Full Speed** (we deliberately run FS; UAC1 audio
   is a full-speed class).
5. Add function drivers *in this order* (order = interface order):
   - **Audio Function Driver** — Audio v1.0 (UAC1), 1 streaming interface,
     read queue size 8.
   - **MSD Function Driver** — 1 LUN.
   - **HID Function Driver** — report send queue 1, report receive queue 1.
   Endpoint numbers: audio iso OUT = 1, MSD bulk = 2, HID interrupt IN = 3.
   Do **not** let MCC renumber them.
6. Audio bottom half, from the BSP audio template (X32 header / WM8904):
   - **WM8904 Codec Driver** (I2C control — the BSP template picks the I2C
     instance wired to the X32 header; accept it and note it in
     ARCHITECTURE.md CROSS-CHECK #3),
   - **I2S Driver** over the SPI/I2S peripheral the template selects, with
     DMA channels for TX,
   - REFCLKO configured by the template at 12.288 MHz for MCLK.
   Codec settings: master clock from REFCLK, 48 kHz, 16-bit, I2S format,
   usage mode **Write** (playback only).
7. MSD media: add **Memory Driver (DRV_MEMORY)** instance 0 over **NVM**
   (internal flash), media start address **0x9D180000**, media size
   **256 KB**. Attach it as the MSD LUN0 media. Disable "erase during
   initialization" / any format-on-boot option.

## 4. Peripherals

8. - Pin **RB12 / SW1**: GPIO input, pull-up enabled, custom name **BTN_MODE**
     (MCC then generates `BTN_MODE_Get()`; if the BSP names SW1 differently,
     keep the custom name — the app code uses `BTN_MODE_*` macros only).
   - Debug UART: enable the UART instance wired to the PKoB4 virtual COM
     port (check the board user guide's "PKoB4 CDC" pin table), 115200 8N1,
     no interrupts (polled TX). Note the instance in
     `firmware/src/app/app_debug.h` (`APP_DEBUG_UART` #define).
   - Core timer: leave free-running (used for debounce/timing reads only).
   - **Disable** unused peripherals the BSP may have enabled (CAN, Ethernet)
     to save power/flash.

## 5. Generate + wire in the app

9. Generate. Then:
   a. Replace generated `src/app.c` and `src/app.h` with the versions in
      `firmware/src/app/`, and add all other `firmware/src/app/*.c` and
      `firmware/msd_image/msd_image.c` to the project.
   b. **Hook point 1 — descriptors**: in generated `src/config/default/
      initialization.c`, the USB device layer init struct
      (`usbDevInitData`) points at a generated
      `USB_DEVICE_MASTER_DESCRIPTOR` table. Change that one field to
      `&gAppUsbMasterDescriptor` (from `usb_descriptors.h`) and delete/ignore
      the generated descriptor tables. Same for the function registration
      table field → `gAppUsbFuncRegistrationTable`. (Two pointer edits.
      Re-apply them after any regeneration; MCC merge will flag them.)
   c. **Hook point 2 — attach**: ensure nothing in generated code calls
      `USB_DEVICE_Attach()` (MCC sometimes offers auto-attach — turn it
      off). The app attaches after installing the personality descriptors.

## 6. Build

10. Build (Ctrl-F11). Expected: clean compile, warnings = 0. If MSD init
    struct fields mismatch your Harmony `usb` version, compare
    `app_msd.c` against a generated `msd_basic` demo from the same version
    (CROSS-CHECK #1) — field names occasionally shift between releases.
11. Run `python3 tools/make_msd_image.py` whenever files in `host-utility/`
    change, then rebuild.
