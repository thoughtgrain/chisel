# 00 · Getting started

This is a first session from the moment MAGPIE starts: shape the drum that's already there, add a synth and an effect, give the effect some movement, load a sample, write a pattern without touching a pad, store a scene, and save. Every screen below is MAGPIE's real screen, rendered by the simulator from the same panel presses you'd make (`make guide` regenerates them), so if the firmware changes, these pictures change with it.

Two habits carry through everything:

- **The ENCODER is the cursor.** Turn it to move through whatever the screen is a list of; push it to do the thing. The pads are shortcuts on top.
- **B1, B2, B3 are this screen's buttons.** Their jobs are printed along the top of the screen, directly above them.

If MAGPIE isn't on your unit yet, [Building it](11-building.md#how-it-gets-onto-a-unit) covers the SD card install.

## 1. Home: SOUND

![SOUND screen for track 1, STRIKE: eight voice bars, then VOICE 1 BD, MODEL ANALOG and TUNE +0 on the top row, DECAY, LEVEL and APX below](img/start-01-home.png)

MAGPIE opens on **SOUND**, the home screen, on track 1 (△). A new project has one sound, a STRIKE drum kit with a beat already in it, and three empty tracks. That's on purpose: a project that starts with four busy tracks is noise to dig out of.

What's on screen, top to bottom:

- The header: the track's shape and number, the screen, the engine, and the page (1/6). DSP on the right is how much of the processing budget the project uses.
- B1–B3's jobs: PAGE −, PAGE +, ENGINE.
- STRIKE's picture: its eight voices, with the selected one outlined.
- Six settings. The highlighted top row is what K1–K3 turn right now.
- The bottom line says what the pads do here.

## 2. Turn a knob

**Turn K3 up.**

![TUNE up from the middle, with a hollow marker further along its bar showing where the knob physically is](img/start-02-turn.png)

TUNE goes up at once. K1–K3 are ordinary knobs with ends, so after a page or track change they're rarely sitting where the value is. Instead of jumping the sound to the knob, MAGPIE moves the value from where it is, in proportion to how far the knob has left to go. The small hollow box on the bar is the knob; keep turning one way and the two meet.

![TUNE after turning back down: the value has met the knob, and the marker is gone](img/start-03-met.png)

From then on the value follows the knob exactly. MIDI CONFIG has a TAKEOVER setting if you'd rather it waited or jumped ([Navigation](04-navigation.md#knob-takeover)).

## 3. Hold SHIFT for the next three

**Hold SHIFT.**

![With SHIFT held, the bottom row DECAY, LEVEL, APX is highlighted](img/start-04-shift-row.png)

While SHIFT is down, the bottom row lights up and K1–K3 turn DECAY, LEVEL and APX instead: this drum's own length, volume and grit. That's the whole page system: three settings on the knobs, three more with SHIFT, and B1/B2 (or the ENCODER) for the next page. The bottom line also reminds you that SHIFT + a pad does what's printed under that pad.

## 4. Play

**Press PLAY.**

![STRIKE playing: the voice bars light as they hit, the drum that was picked stays picked](img/start-05-play.png)

The beat runs. The voice bars light as each one hits. The outlined one is the drum the knobs edit: hit a pad to pick another. The beat never changes it, so you can work on the snare while everything plays.

## 5. Add a synth on track 2

**Press PAD BANK.**

![Track 2, EMPTY: + ADD A SOUND, tap any pad, or B3, to pick one](img/start-06-empty-track.png)

PAD BANK is the track button: A–D are the four tracks. Track 2 (□) is empty, and the screen says how to fill it.

**Push the ENCODER.**

![SOUNDS AND ENGINES: KITS, BASSES (highlighted), LEADS, PADS and KEYS, with how many sounds each has](img/start-07-engine-list.png)

The first lines are sounds by what they're for: kits, basses, leads, pads. Pick one of those and turning plays them. Below are the engines that make them, and anything that wouldn't fit is greyed out. We'll start with an engine here, to see what one is.

**Turn the ENCODER to LATTICE.**

![LATTICE highlighted in the list, 5%](img/start-08-pick-lattice.png)

**Push it again, then play a few pads.**

![SOUND on track 2, LATTICE: MODEL FM, TIMBRE, COLOR; MORPH, APX, TUNING](img/start-09-lattice.png)

LATTICE is loaded. Its pads play degrees of its tuning from ROOT, so the bottom-left pad is always the root. The DSP figure in the header went up by LATTICE's 5%.

**Hold SHIFT and press B3, then turn the ENCODER.**

![PRESETS for LATTICE, with VIBRAPHONE highlighted, and its settings already on the knobs below](img/start-10-presets.png)

Every engine has about thirty **presets** to start from, and yours go in the same list. Turning plays each one as you pass it, so you choose with your ears. Push keeps the one you're on, and B1 puts your own sound back. Here, B1 is about to be pressed.

## 6. How it answers your hand: TOUCH

**Press B1, then hold a pad.**

![TOUCH for LATTICE: a dim curve that dies away for a tap, a bright one that grows for a hold, and a marker where the held note is now; INTO PAD, HOLD 65, TIME 0.89S](img/start-11-touch.png)

B1 goes back a page, and SOUND's last page is **TOUCH**. The first press, and how hard it was, set how the note starts. What happens after that is a path, and **INTO** (K1) picks where it leads: a pad here, or brighter, darker, a growl, a swell, vibrato, an octave, or falling apart. Holding moves along it over TIME, and leaning on the pad moves along it right away. The dim curve is a tap, the bright one a hold, and the marker is the note under your finger.

**Press B1 again, turn K1 to GLITCH, and compare a tap with a hold.**

![2ND for LATTICE: the first sound as a dim curve that dies away, the second as a bright one that rises over it, and a marker where the held note is; 2ND GLITCH, BY EITHER, AFTER 0.37S](img/start-12-second.png)

This page is **2ND**, a second sound on the same track. TOUCH changes the note you're playing. 2ND leaves it alone and brings another sound in beside it when you hold or lean, so a tap can be a plain kalimba and a hold the same kalimba with a glitchy pad underneath. A tap never brings it in, and it's off until you pick one. Turn K1 back to OFF for the rest of this session.

Drums have it too: hold the cowbell and a hand stops it, hold the snare and lean, and it's a press roll. [Navigation](04-navigation.md#touch) has the rest.

**Press B1 once more, turn K1 up, and lean on a pad.**

![LEAN for LATTICE: FILTER +88, a line rising from the finger to the filter with a marker where it is now, FILTER OPENS 88](img/start-13-lean.png)

This page is **LEAN**: leaning moves other things on the track. With FILTER turned up the sound is closed until you lean into it. ECHO, REVERB, DRIVE and GRAINS work the same way, so you can throw one note into the echo and leave the rest dry. SHIFT + − takes it back.

**And once more, then turn K1.**

![ENVELOPE for LATTICE: BELL, with the engine's own waveform behind it, bright under the curve and faint above it; ATTACK 3, DECAY 600, SUSTAIN 60, RELEASE 900](img/start-14-envelope.png)

This page is **ENVELOPE**, a note's loudness from start to finish. K1 picks what kind (here a BELL), and the other knobs set its times. The sound itself is drawn behind it: bright is what's left of it, faint is what the envelope takes away. These four pages, ENVELOPE, LEAN, 2ND and TOUCH, are always the last four, in that order, whichever synth you're on. Turn K1 back to ADSR for the rest of this session.

## 7. The effects chain

**Press KNOB FX.**

![EFFECTS with nothing in the chain yet: LATTICE, then + ADD; B1 says CHAINS and B3 ADD](img/start-15-effects.png)

**EFFECTS** is the track's chain: the engine first, then up to four effects. There are none to begin with. A track should sound like its engine until you decide otherwise.

**Press B3, turn to ECHO and push.**

![ECHO in the chain after LATTICE, with its taps drawn below](img/start-16-echo-on.png)

The chain is along the top: a filled square is on, a hollow one off. The ENCODER walks it, and B3 switches the effect you're on off and on. The pads still play the track, so you can hear what you're turning. To jump straight to a slot, hold KNOB FX and tap its pad.

## 8. Add an effect

**Turn the ENCODER once more, past the end of the chain.**

![+ ADD AN EFFECT: push the ENCODER to pick one](img/start-17-add.png)

Past the last one is **+ ADD**. If you'd rather not choose one at a time, B1 here is **CHAINS**: two or three effects that already work together, played to you as you turn.

**Push, and turn to CHORUS.**

![The EFFECTS list with CHORUS highlighted, 1%](img/start-18-add-list.png)

**Push again.**

![3 CHORUS with its three voices drawn as waves; RATE, DEPTH, DELAY](img/start-19-chorus.png)

CHORUS lands at the end of the chain as slot 3. To move it, hold the ENCODER's push and turn; to remove it, hold ERASE and push.

## 9. Give it movement: a modulator

**Hold B2 and turn K1.**

![MAP △: MOD △ → RATE 100](img/start-20-map.png)

B2 is **MODS**. Holding it while turning a knob ties modulator △ to that setting, here CHORUS's RATE, and how far you turn sets how much it moves it. The header changes to `MAP △` while B2 is held, so it's clear the knobs are mapping, not setting.

**Let go, then tap B2.**

![MOD △ WAVE: a sine wave, CHORUS RATE +100; TYPE WAVE, RATE 1/4, AMOUNT 50](img/start-21-mods.png)

A tap on B2 shows the modulators themselves. △ is a sine wave at 1/4, moving CHORUS RATE by +100. The ENCODER picks the other three modulators (□ ⬡ ○), K1 changes the type (WAVE, RANDOM, FOLLOW, ADSR, SEQ), and B2 again goes back to the chain.

## 10. Load a sample on track 3

**Press PAD BANK, then SAMPLE to come home, push the ENCODER, pick SAMPLER and push.**

![Track 3 (⬡) SAMPLER: an empty waveform frame with PITCH, START, LENGTH](img/start-22-sampler.png)

SAMPLE always brings you back to SOUND. Track 3 (⬡) is now a SAMPLER, holding the short test sample it starts with so there's something to hear.

**Press SAMPLE SELECT.**

![BROWSE: the card's samples, break.wav highlighted](img/start-23-browse.png)

**BROWSE** lists the WAVs in `MAGPIE/samples/` on the card.

**Push to load, and play a pad.**

![SAMPLER with break.wav's waveform; LOADED break.wav · 1022 MB FREE](img/start-24-break.png)

The sample is read into memory once, so a slow card never interrupts the sound. The message says how much sample memory is left.

## 11. Change track from anywhere

**Hold PAD BANK, turn the ENCODER back one click, and let go.**

![TRACK 2 · LATTICE](img/start-25-pad-bank.png)

PAD BANK changes track from any screen, so you never have to go home to switch. A tap goes to the next one, and holding it while you turn (or tap pads 1–4) picks one. SHIFT never does this: you hold SHIFT to reach the bottom row of knobs, and brushing the ENCODER then shouldn't take you anywhere.

## 12. Write a pattern without the pads

**Press SEQ.**

**Push the ENCODER to set step 1. Turn four clicks and push, four more and push, three more and push.**

![STEPS for LATTICE: steps 1, 5, 9 and 12 filled in, and the sound's own six settings](img/start-26-steps.png)

That's a four-step pattern, written with the ENCODER alone. The pads do the same thing faster (each pad is a step), but nothing here needs them. On STRIKE it opens on the drum you hit last: hit the snare, press SEQ, and the pads are the snare's sixteen steps. The knobs still shape the sound, just as they did on SOUND. The three buttons above the screen are tabs: B1 **NOTE** is one step's note, B2 **SOUND** is what you see here, and B3 **VALUES** is one setting across the steps.

**Hold the ENCODER's push and turn K2.**

![STEP 12, with its note in the title: TIMBRE has a star, and a taller bar on step 12 of the sixteen](img/start-27-lock.png)

While a step is held (by its pad, or the push), the title says what's on it, and the same knobs change **only that step**. The `*` marks a setting that's its own here, and the bars show that setting on all sixteen. Up to eight a step.

For chords, press SEQ RECORD while it's stopped, play one, let go, and play the next: each goes in the next step. Hold a chord and turn the ENCODER for how many steps it lasts.

![STEPS with REC on: a chord is held, and LASTS 4 STEPS](img/flow-write.png)

Press SEQ RECORD again and the pads are steps. **Press B3 for VALUES**, one setting across every step: K1 picks which, a pad picks the step, K2 sets it. A solid block under a bar means something plays there. A dash means nothing does, so there's nothing to set.

![VALUES: sixteen steps, with a bar and a solid block where something plays, and one of them picked](img/flow-values.png)

**Press B2** for the sound again.

**Let go, hold SHIFT and press SEQ** (STEP EDIT is printed under it).

![STEP EDIT, step 12 of LATTICE: the same screen, with step 12 boxed](img/start-28-step-edit.png)

**STEP EDIT** is the same screen with a step held for you. A pad picks a step and plays it, and never switches it on or off, so you can look around a pattern without changing it. The knobs change the picked step, and a push turns it on or off. SEQ goes back to the grid.

## 13. Press it to tape

Played something good without recording? While the song plays, **hold SEQ and press LOOP**, and what you just played becomes steps. ([Capture](04-navigation.md#steps--seq) has the rest.)

To play it in on purpose, press SEQ RECORD, then PLAY, and play the pads. On a synth the pattern gets longer as you go, up to 8 bars, and SEQ RECORD again ends it at 1, 2, 4 or 8. On drums it goes round at the length it has, so you can pile hits up. How you leaned on each note is written too.

**Press SAMPLE to come home, let the pattern play for a bar or two, and press LOOP twice.** The first opens RECORD, so you can see what the second does.

![RECORD, PRESSED 1 BAR: the steps are on the tape now, and B2 LIFT brings them back](img/start-29-press.png)

Every track has a **tape**: a loop beside its engine. LOOP presses the last bars the track played onto it, in time, and takes the steps off the engine. It sounds the same, but the engine is free now: play something over the loop and press again for a second layer, or pick another sound with B3 and layer that. Nothing has to be armed, because MAGPIE always keeps the last half minute.

**This is the tape** (SAMPLE RECORD opens it from anywhere).

![RECORD for track 2: the loop's waveform with the playhead, TAPE 1 BAR 1 LAYER; FROM INPUT, BARS AUTO 1, TAPE 100](img/start-30-tape.png)

B3 PRESS adds a layer, B2 LIFT takes the last one off and gives its steps back, and K3 is the tape's level. SHIFT + − undoes a press from anywhere.

## 14. Store a scene

**Press SEQ twice, turn the ENCODER one click, and push.** The first press is STEPS, the second is SCENES.

![SCENES, bank A: scene 2 stored and lit](img/start-31-scene.png)

A scene is a section of a song. It holds every track's engine, effects, steps, tape and mutes, and you're always in one: whatever you change belongs to it. Track 2 can be a LATTICE in the verse and a SWARM in the chorus. Scene 2 starts as a copy of scene 1, so change something, then push on scene 1 and back to hear them as two sections.

## 15. Put the sections in order: SONG

**Press B1, then tap pads 1 and 2.**

![SONG: BARS 4 on K1, and the line SONG · 1x4 · 2x4 at the bottom](img/start-32-song.png)

Each tap adds a part, and K1 sets how many bars the next one lasts. B1 finishes, PLAY starts the song from the top, and it stops at the end. To record it, press SHIFT + SEQ RECORD first: the recording waits for PLAY and saves itself on the card when the song is over.

## 16. Mix

**Press MUTE.**

![MIX, track 2: meters for all four tracks; LEVEL, PAN, FILTER; sends to the other tracks](img/start-33-mix.png)

The ENCODER picks the track, B3 mutes it, SHIFT + B3 solos it, and B2 goes on to the pages for the whole mix: MAIN, EQ and OTT. The knobs are level, pan and filter, and SHIFT + knobs send to the other tracks.

## 17. When you're not sure: the MENU and HELP

**Hold SHIFT and push the ENCODER.**

![MENU: HELP S+PUSH, MIDI CONFIG S+PAD 8, INPUT CONFIG S+SAMPLE, METRONOME S+TAP, FLEX BEAT S+PAD FX](img/start-34-menu.png)

The **MENU** names every SHIFT job, with its shortcut beside it (S means SHIFT). You never need to remember which pad a job lives under.

**Push to choose HELP, then turn K2.**

![HELP on MIX: a drawing of the panel with K2 filled; K2 turns PAN, with SHIFT the send to ○4](img/start-35-help.png)

In HELP nothing acts. Every control explains what it does on the screen you're on, and the drawing marks it. SHIFT + push leaves HELP.

## 18. Save

**Hold SHIFT and press pad 16** (PROJECT, printed under it), or pick PROJECT in the MENU.

![PROJECT: SAVE AS NEW highlighted, SD CARD ACCESS below](img/start-36-project.png)

**Push.**

![SAVED PROJECT-1](img/start-37-saved.png)

The project, with its steps, scenes, tapes, song, effects and modulators, is saved to the card under `MAGPIE/projects/`. Samples loaded from the card are remembered by where they are; ones recorded in MAGPIE are written into the project's own folder. From now on PROJECT offers SAVE PROJECT-1 as well as SAVE AS NEW.

## Where next

- [A downtempo track](16-a-whole-track.md) is a song from an empty project to the finished recording, with audio at each stage. [BREAK TECHNO](19-break-in.md) is a loud one, built on the slicers.
- [Navigation](04-navigation.md) has every screen in full: the arp, GEN, Flex Beat, recording, MIDI and the settings pages.
- [Hardware and labels](02-hardware.md) maps every printed label, SHIFT jobs included.
- [Write a synth](14-tutorial-synth.md), [a drum](21-tutorial-drum.md) or [an effect](15-tutorial-effect.md) of your own. No experience needed.
- To leave MAGPIE, hold **SHIFT + STOP** for a second, or pick BACK TO AKAI'S OS at the end of the MENU. What you were doing is kept as LAST-SESSION in PROJECT, and the stock app starts again.
