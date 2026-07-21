PHONE-CODE DEVICE
=================

This USB gadget is three devices in one:
  * a sound card (48 kHz stereo output)
  * this USB drive
  * a one-key keyboard OR a one-button game controller

SWITCHING THE BUTTON PERSONALITY
--------------------------------
Needs Python 3 on your computer (python.org).

From this drive, run:

    python3 MODESW.PY gamepad
    python3 MODESW.PY keyboard --key a
    python3 MODESW.PY keyboard --key f5 --mods ctrl,shift

The device saves the choice, disconnects, and comes back in the new mode
a few seconds later. The setting survives unplugging.

The hardware button (SW1 on the board) then either types your configured
key or presses gamepad button 1.

Run "python3 MODESW.PY --help" for all keys and modifiers.
