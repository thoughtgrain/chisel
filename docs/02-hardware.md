# 02 · Hardware and labels

The rule here is simple: **a button does what's printed on it, and SHIFT + a control does what's printed under it.** I took the labels from Akai's MPC Sample guide for firmware 1.4, shift functions included, and checked each one against what the stock firmware does with it. Where CHISEL's job matches stock, muscle memory transfers. Where it can't (stock has things CHISEL doesn't), the screen says so instead of doing something else under the same name.

## Control inventory

| Control | MPC Sample | CHISEL |
| --- | --- | --- |
| Screen | Color LCD, B1–B3 directly above it | Monochrome soft white; B1–B3's jobs print along the top edge |
| K1–K3 | Absolute knobs | Three settings; SHIFT + K1–K3 the next three |
| ENCODER | Endless, with a push | The cursor: steps through what the screen is a list of, push does it. SHIFT + turn: the track. SHIFT + push: the MENU |
| − / + | Buttons (SHIFT = undo/redo) | Previous / next, like the ENCODER; SHIFT undoes and redoes |
| SHIFT | Modifier | The printed SHIFT jobs, and K1–K3's second three |
| ERASE | ERASE (SHIFT = COPY) | Hold + a pad, knob or push to clear or reset; SHIFT copies and pastes |
| Pads | 16 RGB, velocity + poly aftertouch | Play, and shortcuts for what the ENCODER also reaches |
| Fader | One | One job everywhere, picked with SHIFT + pad 9 |

## Every label, mapped

| MPC label | SHIFT label | CHISEL | Matches stock |
| --- | --- | --- | --- |
| **SAMPLE** | INPUT CONFIG | **SOUND**: the pads play the track, the knobs shape its engine. SHIFT: input, gain and monitoring | yes |
| **SEQ** | STEP EDIT | **SCENES**: 128 scenes, cue and morph. SHIFT: **STEPS** | close (stock's SEQ is one sequence) |
| **PAD FX** | FLEX BEAT | **PERFORM**: 12 pressure macros and the engine's actions. SHIFT: repeats, reverse, half speed, tape stop, gate | yes |
| **KNOB FX** | FX SELECT | **EFFECTS**: the chain and four modulators. SHIFT: what's in the selected slot | close (Akai's plugins only run in stock) |
| **MUTE** | UNMUTE ALL | **MIX**: mute, solo, level, pan, filter, sends | yes |
| **16 LEVELS** | TYPE | The pads as a scale. SHIFT: SCALE, VELOCITY or TUNE | yes |
| **CHOP** | NOTE ON | Slices on the pads. SHIFT: slices held or played out | yes |
| **LOOP** | REVERSE | Loops the sample on SAMPLER and STRETCH; on every other engine, presses what the track just played onto its tape. SHIFT reverses | yes, and more |
| **NOTE REPEAT** | (triplet) | The track's arp, plain note repeat by default; SHIFT swaps straight and triplet | yes, and more |
| **PAD BANK** | (previous) | The track, A–D; scene banks in SCENES | different (stock: pad banks) |
| **ERASE** | COPY | Clear or reset; SHIFT copies, again on the target pastes | yes |
| **SAMPLE SELECT** | SAVE SAMPLE | **BROWSE** the card's WAVs; SHIFT saves the track's sample | yes |
| **TAP TEMPO** | METRONOME | Tap tempo, hold + ENCODER sets it. SHIFT: click, level, count-in, rec quantize | yes |
| **SAMPLE RECORD** | RECALL | **RECORD** into a track. SHIFT: the last 25 s of input | yes |
| **SEQ RECORD** | (main) | Record the sequencer; SHIFT records the main output to a file | yes |
| **PLAY** | CONTINUE | Play from the top (with COUNT-IN when armed); SHIFT plays from where it stopped | yes |
| **STOP** | | Stop. Held with SHIFT for a second: quit to the stock app | yes |
| **B1 B2 B3** | | This screen's buttons; their jobs print above them | yes |

## SHIFT + pad, as printed

| Pad | Printed label | CHISEL |
| --- | --- | --- |
| 1 | FULL LEVEL | Every pad at full velocity |
| 2 | HALF SEQ | Halve the focused track's pattern |
| 3 | DOUBLE SEQ | Double it |
| 4 | COUNT-IN | A bar of clicks before recording the sequencer |
| 5 | COMPRESSOR | The main compressor, in steps |
| 6 | HALF SPEED | A STREAM or LOOPER at half speed |
| 7 | DOUBLE SPEED | At double speed |
| 8 | MIDI CONFIG | Ports, channels, notes out, clock, thru, program change, MIDI LEARN, takeover |
| 9 | FADER | The fader's one job: track level, scene morph, macro, APX or main |
| 10 | REC QUANTIZE | Recorded notes onto steps, or keeping their timing |
| 11 | RESAMPLE | RECORD, from the main output |
| 12 | SONG | Chain scenes |
| 13 | TRIM SAMPLE | START and LENGTH on SOUND |
| 14 | TIME CORRECT | Every note of the track back onto its step |
| 15 | WARP | STREAM or STRETCH follows the tempo |
| 16 | PROJECT | Save, load, and SD CARD ACCESS (stock's) |

Every one of these is also in the **MENU** (SHIFT + ENCODER PUSH) by name, with its shortcut beside it.

## Without the pads

CHISEL may move to other hardware one day, so I don't want anything that only the pads can reach. The ENCODER, its push, B1–B3 and SHIFT get everywhere: SHIFT + turn picks the track; on EFFECTS a turn past the chain is + ADD and a held push moves an effect; on SCENES and STEPS the ENCODER is a cursor and a push stores, cues or toggles; on MIX and RECORD it picks the track; the MENU names every SHIFT job. The [Navigation](04-navigation.md) chapter has each screen's details. What's specific to this panel (note numbers, CCs, LEDs) lives in one file, `src/hal/surface.cpp`.

## What CHISEL doesn't do that stock does

- **Akai's Knob FX plugins.** They're loaded by the stock app, which CHISEL replaces. The effects list names them so it's clear.
- **SD CARD ACCESS** over USB is the stock app's. PROJECT says how to get there: hold SHIFT + STOP to quit, then use stock's.
- **The 5 V SYNC OUT pulse.** I haven't found it from Linux yet. MIDI clock and MTC both work, in and out.
- **Usage Monitor.** MIX's MAIN page shows CHISEL's own DSP load instead.

## The control surface

Under the panel, the pads, buttons, knobs, fader and LEDs are one microcontroller speaking plain MIDI to the Linux side. Pads send velocity and per-pad poly aftertouch, K1–K3 and the fader are 7-bit absolute, the ENCODER is relative, button LEDs take off, dim or full, B1–B3 have no LEDs, and each pad takes 7-bit RGB. The full table, and what it changes in the design, is in [Building it](11-building.md#the-controls-in-chisels-terms).

## Physical layout

![CHISEL on an MPC Sample-style top panel, drawn without logos](img/chisel-device.png)

This is my own drawing of the panel, traced from a product photo, with no logos. The screen in it is CHISEL's STRIKE page at true 320 × 240 pixels, and the pads are lit as Track view.

What the real panel shows:

- **Top band:** the main volume knob, PAD BANK lights (A, B, C, D…), the display with **B1–B3 directly above it**, level meters, and the speaker.
- **Left column:** SAMPLE, SEQ, PAD FX, KNOB FX (MODE), then SHIFT and PAD BANK, the fader, then ERASE (shift **COPY**) and NOTE REPEAT.
- **Center:** **K1, K2, K3 in a row** just below the top band, spread wider than the display, then the 4 × 4 pads with their SHIFT labels printed underneath.
- **Right column:** CHOP, MUTE, LOOP, 16 LEVELS (PAD PLAY), SAMPLE SELECT, TAP TEMPO, the **ENCODER beside the pads**, −/+, SAMPLE RECORD, SEQ RECORD, STOP, PLAY.

Two findings change the spec. The second is applied in v0.4; the first is still in [open questions](10-open-questions.md):

1. **The ENCODER isn't in a row with K1–K3.** It sits to the right of the pads, lower down. The "row of four" idea still works logically (K1–K3, then the ENCODER as column 4), but it isn't a physical row. Akai's own screens show three values along the bottom, one per knob, which points to three columns per row with the ENCODER on a fourth.
2. **ERASE has COPY printed under it.** So SHIFT + ERASE is now COPY, an exact label fit. That freed the Track view pad it used to take, which the lane now uses.
