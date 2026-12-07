CHISEL for the Akai MPC Sample
==============================

Unofficial. It can void your warranty. Back up your SD card first.
CHISEL never writes to the unit's flash: it runs from RAM, and the stock app
comes back when you leave it (hold SHIFT + STOP for a second) or switch off.

With SampleBoot (recommended)
1. Install SampleBoot on the card: https://github.com/pxcm/SampleBoot
2. Copy this CHISEL folder into autorun/mods/ on the card.
3. Switch on and pick CHISEL in the menu. If it doesn't start within a minute,
   SampleBoot starts the stock app instead.

Firmware 1.4 needs Developer Mode on (MIDI Config > Dev Enhancements).

Your samples: put .wav files in CHISEL/samples/ at the top of the card.
Projects save to CHISEL/projects/ (SHIFT + pad 16).
A log of the last run is written to autorun/last-run.log next to this file.

More: https://thoughtgrain.github.io/chisel/spec/11-building/
