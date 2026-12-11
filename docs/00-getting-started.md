# 00 · Getting started

This is a first session from the moment CHISEL starts: shape the drum that's already there, add a synth and an effect, give the effect some movement, load a sample, write a pattern without touching a pad, store a scene, and save. Every screen below is CHISEL's real screen, rendered by the simulator from the same panel presses you'd make (`make guide` regenerates them), so if the firmware changes, these pictures change with it.

Two habits carry through everything:

- **The ENCODER is the cursor.** Turn it to move through whatever the screen is a list of; push it to do the thing. The pads are shortcuts on top.
- **B1, B2, B3 are this screen's buttons.** Their jobs are printed along the top of the screen, directly above them.

If CHISEL isn't on your unit yet, [Building it](11-building.md#how-it-gets-onto-a-unit) covers the SD card install.

## 1. Home: SOUND

![SOUND screen for track 1, STRIKE: eight voice bars, then VOICE 1 BD, MODEL ANALOG and TUNE +0 on the top row, DECAY, TONE and SNAP below](img/start-01-home.png)

CHISEL opens on **SOUND**, the home screen, on track 1 (△). A new project has one sound, a STRIKE drum kit with a beat already in it, and three empty tracks. I kept it that way on purpose: a project that starts with four busy tracks is noise to dig out of.

What's on screen, top to bottom:

- The header: the track's shape and number, the screen, the engine, and the page (1/3). DSP on the right is how much of the processing budget the project uses.
- B1–B3's jobs: PAGE −, PAGE +, ENGINE.
- STRIKE's picture: its eight voices, with the selected one outlined.
- Six settings. The highlighted top row is what K1–K3 turn right now.
- The bottom line says what the pads do here.

## 2. Turn a knob: Catch

**Turn K3 all the way up.**

![K3 · TURN DOWN TO CATCH: a hollow marker on TUNE's bar shows where the knob physically is](img/start-02-catch.png)

Nothing changed, and the screen says why: `K3 · TURN DOWN TO CATCH`. K1–K3 are ordinary knobs, so after a page or track change they're rarely sitting where the value is. Instead of jumping the sound, CHISEL waits until the knob reaches the value. The small hollow box on TUNE's bar is where the knob physically is.

**Turn it back down past the middle, then up a little.**

![TUNE now reads +8](img/start-03-caught.png)

Once the knob passes the value it catches, and from then on the value follows it exactly. If you'd rather the knobs jump or scale, MIDI CONFIG has a TAKEOVER setting for each ([Navigation](04-navigation.md#knob-takeover)).

## 3. Hold SHIFT for the next three

**Hold SHIFT.**

![With SHIFT held, the bottom row DECAY, TONE, SNAP is highlighted](img/start-04-shift-row.png)

While SHIFT is down, the bottom row lights up and K1–K3 turn DECAY, TONE and SNAP instead. That's the whole page system: three settings on the knobs, three more with SHIFT, and B1/B2 (or the ENCODER) for the next page. The bottom line also reminds you that SHIFT + a pad does what's printed under that pad.

## 4. Play

**Press PLAY.**

![STRIKE playing: the voice bars light as they hit, the selected voice follows the beat](img/start-05-play.png)

The beat runs. The voice bars light as each one hits, and the screen follows the voice that just played, so the knobs always reach what you're hearing.

## 5. Add a synth on track 2

**Press PAD BANK.**

![Track 2, EMPTY: + ADD A SOUND, tap any pad, or B3, to pick one](img/start-06-empty-track.png)

PAD BANK is the track button: A–D are the four tracks. Track 2 (□) is empty, and the screen says how to fill it.

**Push the ENCODER.**

![The SOURCES list, STREAM highlighted, with each engine's DSP cost](img/start-07-engine-list.png)

That's the list of engines, each with what it costs out of the DSP budget. Anything that wouldn't fit is greyed out.

**Turn the ENCODER to LATTICE.**

![LATTICE highlighted in the list, 5%](img/start-08-pick-lattice.png)

**Push it again, then play a few pads.**

![SOUND on track 2, LATTICE: MODEL FM, TIMBRE, COLOR; MORPH, ATTACK, DECAY](img/start-09-lattice.png)

LATTICE is loaded. Its pads play degrees of its tuning from ROOT, so the bottom-left pad is always the root. The DSP figure in the header went up by LATTICE's 5%.

## 6. The effects chain

**Press KNOB FX.**

![EFFECTS, slot 2 GRAINS OFF, B3 says BYPASSED](img/start-10-effects.png)

**EFFECTS** is the track's chain: the engine first, then GRAINS, RESONATOR, DRIVE and ECHO. They all start switched off. A track should sound like its engine until you decide otherwise, and switched-off effects cost nothing.

**Turn the ENCODER to ECHO and press B3.**

![5 ECHO with its tap picture, ECHO ON](img/start-11-echo-on.png)

The ENCODER walks the chain, and B3 switches the selected effect on or off. Pads 1–12 jump straight to a slot, if you'd rather.

## 7. Add an effect

**Turn the ENCODER once more, past the end of the chain.**

![+ ADD AN EFFECT: push the ENCODER to pick one](img/start-12-add.png)

Past the last slot is **+ ADD**.

**Push, and turn to CHORUS.**

![The EFFECTS list with CHORUS highlighted, 1%](img/start-13-add-list.png)

**Push again.**

![6 CHORUS with its three voices drawn as waves; RATE, DEPTH, DELAY](img/start-14-chorus.png)

CHORUS lands at the end of the chain as slot 6. To move it, hold the ENCODER's push and turn; to remove it, hold ERASE and push.

## 8. Give it movement: a modulator

**Hold B2 and turn K1.**

![MAP △: MOD △ → RATE 94](img/start-15-map.png)

B2 is **MODS**. Holding it while turning a knob ties modulator △ to that setting, here CHORUS's RATE, and how far you turn sets how much it moves it. The header changes to `MAP △` while B2 is held, so it's clear the knobs are mapping, not setting.

**Let go, then tap B2.**

![MOD △ WAVE: a sine wave, CHORUS RATE +94; TYPE WAVE, RATE 1/4, AMOUNT 50](img/start-16-mods.png)

A tap on B2 shows the modulators themselves. △ is a sine wave at 1/4, moving CHORUS RATE by +94. The ENCODER picks the other three modulators (□ ⬡ ○), K1 changes the type (WAVE, RANDOM, FOLLOW, ADSR, SEQ), and B2 again goes back to the chain.

## 9. Load a sample on track 3

**Press PAD BANK, then SAMPLE to come home, push the ENCODER, pick SAMPLER and push.**

![Track 3 (⬡) SAMPLER: an empty waveform frame with PITCH, START, LENGTH](img/start-17-sampler.png)

SAMPLE always brings you back to SOUND. Track 3 (⬡) is now a SAMPLER with nothing in it yet.

**Press SAMPLE SELECT.**

![BROWSE: the card's samples, break.wav highlighted](img/start-18-browse.png)

**BROWSE** lists the WAVs in `CHISEL/samples/` on the card.

**Push to load, and play a pad.**

![SAMPLER with break.wav's waveform; LOADED break.wav · 1022 MB FREE](img/start-19-break.png)

The sample is read into memory once, so a slow card never interrupts the sound. The message says how much sample memory is left.

## 10. Change track from anywhere

**Hold SHIFT and turn the ENCODER back one click.**

![TRACK 2 · LATTICE](img/start-20-shift-encoder.png)

SHIFT + ENCODER changes track from any screen, so you never have to go home to switch.

## 11. Write a pattern without the pads

**Hold SHIFT and press SEQ** (STEP EDIT is printed under it).

**Push the ENCODER to set step 1. Turn four clicks and push, four more and push, three more and push.**

![STEPS for LATTICE: steps 1, 5, 9 and 12 set; NOTE 0, VEL 80, LENGTH 90%](img/start-21-steps.png)

That's a four-step pattern, written with the ENCODER alone. The pads do the same thing faster (each pad is a step), but nothing here needs them. The knobs set the selected step's NOTE, VEL and LENGTH; SHIFT gives CHANCE, COND and NUDGE.

**Hold the ENCODER's push and turn K2.**

![LOCK · STEP 12: TIMBRE* 8.00, 1/8 LOCKS](img/start-22-lock.png)

While the push is held, the knobs set the sound's own settings for that one step: a **lock**. Here step 12 plays with TIMBRE at 8.00, and the `*` marks a locked setting. Up to eight locks per step.

## 12. Store a scene

**Press SEQ, turn the ENCODER one click, and push.**

![SCENES, bank A: scene 2 stored and lit](img/start-23-scene.png)

**SCENES** holds 128 snapshots of every track's settings. The ENCODER moves across the cells; a push stores an empty one or cues a stored one. Switch the fader to SCENE MORPH (SHIFT + pad 9) and it crossfades between the playing scene and the cued one.

## 13. Mix

**Press MUTE.**

![MIX, track 2: meters for all four tracks; LEVEL, PAN, FILTER; sends to the other tracks](img/start-24-mix.png)

The ENCODER picks the track, B1 mutes it, B2 solos it, B3 shows MAIN. The knobs are level, pan and filter, and SHIFT + knobs send to the other tracks.

## 14. When you're not sure: the MENU and HELP

**Hold SHIFT and push the ENCODER.**

![MENU: HELP S+PUSH, MIDI CONFIG S+PAD 8, INPUT CONFIG S+SAMPLE, METRONOME S+TAP, FLEX BEAT S+PAD FX](img/start-25-menu.png)

The **MENU** names every SHIFT job, with its shortcut beside it (S means SHIFT). You never need to remember which pad a job lives under.

**Push to choose HELP, then turn K2.**

![HELP on MIX: a drawing of the panel with K2 filled; K2 turns PAN, with SHIFT the send to ○4](img/start-26-help.png)

In HELP nothing acts. Every control explains what it does on the screen you're on, and the drawing marks it. SHIFT + push leaves HELP.

## 15. Save

**Hold SHIFT and press pad 16** (PROJECT, printed under it), or pick PROJECT in the MENU.

![PROJECT: SAVE AS NEW highlighted, SD CARD ACCESS below](img/start-27-project.png)

**Push.**

![SAVED PROJECT-1](img/start-28-saved.png)

The project, with its patterns, scenes, effects and modulators, is saved to the card under `CHISEL/projects/`. Samples loaded from the card are remembered by where they are; ones recorded in CHISEL are written into the project's own folder.

## Where next

- [Navigation](04-navigation.md) has every screen in full: the arp, GEN, Flex Beat, recording, MIDI and the settings pages.
- [Hardware and labels](02-hardware.md) maps every printed label, SHIFT jobs included.
- To leave CHISEL, hold **SHIFT + STOP** for a second. The stock app starts again.
