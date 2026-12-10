CHISEL for the Akai MPC Sample
==============================

Unofficial. It can void your warranty. Back up your SD card first.
CHISEL never writes to the unit's flash: it runs from RAM, and the stock app
comes back when you leave it (hold SHIFT + STOP for a second) or switch off.

Firmware 1.4
1. Turn on Developer Mode: SHIFT + pad 8 (MIDI CONFIG), scroll to the bottom,
   Dev Enhancements (Beta), B3 OK, then confirm Developer Mode.
2. Copy autorun.sh, the autorun folder and the CHISEL folder to the top of the
   card. If the card already has an autorun folder or autorun.sh, move them
   somewhere safe first.
3. Switch on. The stock app starts, then asks to run the autorun script:
   choose Yes. A few seconds later CHISEL starts.

Firmware 1.3.0.12
Copy the autorun folder and the CHISEL folder to the top of the card. Don't
change anything inside autorun: the unit won't run it if those files change.

With SampleBoot
Copy the autorun folder into autorun/mods/ on the card and rename it CHISEL.
Copy the CHISEL folder to the top of the card. Don't copy the top autorun.sh:
SampleBoot has its own.

To stop CHISEL starting, remove the card, or rename the autorun folder to
autorun-off. If it ever hangs, hold POWER until the unit switches off.

Your samples: .wav files in CHISEL/samples/. Projects save to CHISEL/projects/
(SHIFT + pad 16). autorun/launch.log says how the last start went, step by step,
and autorun/last-run.log is what CHISEL itself said.

More: https://thoughtgrain.github.io/chisel/spec/11-building/
