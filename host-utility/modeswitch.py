#!/usr/bin/env python3
"""Phone-Code mode-switch utility.

Run this from the device's USB drive (the PHONECODE volume). It writes
MODE.CFG next to itself; the firmware notices within ~2 seconds, saves the
setting, and reboots into the selected personality.

Examples:
    python3 modeswitch.py gamepad
    python3 modeswitch.py keyboard --key a
    python3 modeswitch.py keyboard --key f5 --mods ctrl,shift
    python3 modeswitch.py keyboard --key b --path /media/user/PHONECODE

The record layout matches APP_CONFIG in the firmware
(firmware/src/app/app_config_store.h): 20 bytes,
<magic u32><version u16><length u16><mode u8><key u8><mods u8><rsvd u8>
<generation u32><crc32 u32>, all little-endian, CRC-32 (IEEE) over the
first 16 bytes. The generation counter increments on every write; the
firmware acts only on a generation it hasn't persisted yet.
"""

import argparse
import os
import struct
import sys
import zlib

MAGIC = 0x314D4350  # 'PCM1'
VERSION = 1
RECORD_LEN = 20
MODE_KEYBOARD = 0
MODE_GAMEPAD = 1
CFG_NAME = "MODE.CFG"

KEYMAP = {}
for i, c in enumerate("abcdefghijklmnopqrstuvwxyz"):
    KEYMAP[c] = 0x04 + i
for i, c in enumerate("123456789"):
    KEYMAP[c] = 0x1E + i
KEYMAP["0"] = 0x27
KEYMAP.update({
    "enter": 0x28, "esc": 0x29, "backspace": 0x2A, "tab": 0x2B,
    "space": 0x2C, "minus": 0x2D, "equals": 0x2E,
})
for i in range(12):
    KEYMAP["f%d" % (i + 1)] = 0x3A + i

MODMAP = {
    "ctrl": 0x01, "shift": 0x02, "alt": 0x04,
    "gui": 0x08, "win": 0x08, "cmd": 0x08,
    "rctrl": 0x10, "rshift": 0x20, "ralt": 0x40, "rgui": 0x80,
}


def read_generation(path):
    try:
        with open(path, "rb") as f:
            data = f.read(RECORD_LEN)
        if len(data) == RECORD_LEN:
            magic, _, _, _, _, _, _, gen, crc = struct.unpack(
                "<IHHBBBBII", data)
            if magic == MAGIC and crc == zlib.crc32(data[:16]) & 0xFFFFFFFF:
                return gen
    except OSError:
        pass
    return 0


def build_record(mode, key, mods, generation):
    body = struct.pack("<IHHBBBBI", MAGIC, VERSION, RECORD_LEN,
                       mode, key, mods, 0, generation)
    return body + struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF)


def main():
    p = argparse.ArgumentParser(description="Switch the Phone-Code device "
                                "between keyboard and gamepad personalities.")
    p.add_argument("mode", choices=["keyboard", "gamepad"])
    p.add_argument("--key", default="a",
                   help="key to type in keyboard mode (default: a); one of: "
                        + ", ".join(sorted(KEYMAP)))
    p.add_argument("--mods", default="",
                   help="comma-separated modifiers, e.g. ctrl,shift,alt,gui")
    p.add_argument("--path", default=os.path.dirname(os.path.abspath(__file__)),
                   help="volume mount point (default: this script's folder)")
    args = p.parse_args()

    if args.key.lower() not in KEYMAP:
        sys.exit("Unknown key %r. Choose from: %s"
                 % (args.key, ", ".join(sorted(KEYMAP))))
    key = KEYMAP[args.key.lower()]

    mods = 0
    for m in filter(None, (s.strip().lower() for s in args.mods.split(","))):
        if m not in MODMAP:
            sys.exit("Unknown modifier %r. Choose from: %s"
                     % (m, ", ".join(sorted(MODMAP))))
        mods |= MODMAP[m]

    mode = MODE_GAMEPAD if args.mode == "gamepad" else MODE_KEYBOARD
    cfg_path = os.path.join(args.path, CFG_NAME)
    generation = read_generation(cfg_path) + 1

    with open(cfg_path, "wb") as f:
        f.write(build_record(mode, key, mods, generation))
        f.flush()
        os.fsync(f.fileno())
    if hasattr(os, "sync"):
        os.sync()

    if mode == MODE_GAMEPAD:
        print("Requested: GAMEPAD mode (generation %d)" % generation)
    else:
        desc = "+".join([m for m in ("ctrl", "shift", "alt", "gui")
                         if mods & MODMAP[m]] + [args.key.lower()])
        print("Requested: KEYBOARD mode, sends '%s' (generation %d)"
              % (desc, generation))
    print("Wrote %s — the device will disconnect and reconnect in the new "
          "mode within a few seconds. If it does not, eject/replug and "
          "check that this file is on the device's own volume." % cfg_path)


if __name__ == "__main__":
    main()
