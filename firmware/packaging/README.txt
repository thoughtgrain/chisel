MAGPIE for the Akai MPC Sample
==============================

Unofficial. It can void your warranty. Back up your SD card first.
MAGPIE never writes to the unit's flash: it runs from RAM, and the stock app
comes back when you leave it (hold SHIFT + STOP for a second, or MENU,
BACK TO AKAI'S OS) or switch off.

Firmware 1.4
1. Turn on Developer Mode: SHIFT + pad 8 (MIDI CONFIG), scroll to the bottom,
   Dev Enhancements (Beta), B3 OK, then confirm Developer Mode.
2. Copy autorun.sh, the autorun folder and the MAGPIE folder to the top of the
   card. If the card already has an autorun folder or autorun.sh, move them
   somewhere safe first.
3. Switch on. The stock app starts, then asks to run the autorun script:
   choose Yes. A few seconds later MAGPIE starts.

Firmware 1.3.0.12
Copy the autorun folder and the MAGPIE folder to the top of the card. Don't
change anything inside autorun: the unit won't run it if those files change.

Coming from CHISEL
This is the same firmware with a new name. Replace autorun.sh and the autorun
folder, add the MAGPIE folder, and leave the CHISEL folder where it is. The
first start copies what's in it into MAGPIE, and says how far it's got. When
your projects open as they should, you can delete the CHISEL folder.

With SampleBoot
Copy the autorun folder into autorun/mods/ on the card and rename it MAGPIE.
Copy the MAGPIE folder to the top of the card. Don't copy the top autorun.sh:
SampleBoot has its own.

To stop MAGPIE starting, remove the card, or rename the autorun folder to
autorun-off. If it ever hangs, hold POWER until the unit switches off.

If a screen ever changes by itself, leave MAGPIE with SHIFT + STOP and look at the
end of autorun/last-run.log: it names the control behind every change of screen.

To switch off: press POWER, then POWER again. Your session is kept first.

Updating: copy the new autorun folder and autorun.sh over the old ones. Don't replace
your MAGPIE folder, or your projects go with it: copy what you want from the new one
into it. MAGPIE/projects has three whole songs to play and take apart: WHOLE-TRACK, a
slow one, BREAK-IN, a techno one, and BLUE MAGPIE, a jazz blues with an organ.

Your samples: .wav files in MAGPIE/samples/. Projects save to MAGPIE/projects/
(SHIFT + pad 16). When you leave, what you were doing is kept there as
LAST-SESSION. autorun/launch.log says how the last start went, step by step,
and autorun/last-run.log is what MAGPIE itself said.

Make your own: a .syn (synth) or .efx (effect) text file in MAGPIE/modules/ shows
up in the lists. There are examples there to open and change, and a tutorial at
https://thoughtgrain.github.io/magpie/spec/14-tutorial-synth/
Presets you save go to MAGPIE/presets/. Your own tunings (.scl) go in
MAGPIE/tunings/ and wavetables (.wav) in MAGPIE/wavetables/.

Hear the screen: connect the unit by USB and open
https://thoughtgrain.github.io/magpie/listen/ in Chrome, Edge or Firefox.

More: https://thoughtgrain.github.io/magpie/spec/11-building/
