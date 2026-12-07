# 02 · Hardware and labels

The rule here is simple: **if the MPC Sample has a printed label, CHISEL uses it for the closest S-4 function.** The labels below come from Akai's MPC Sample guide, shift functions included. Where a label is an exact match for the S-4 idea, muscle memory transfers. Where it's only a good match, the screen confirms what's happening.

## Control inventory

| Control | Torso S-4 | MPC Sample | How CHISEL bridges them |
| --- | --- | --- | --- |
| Screen | Color LCD | Color LCD, B1–B3 directly above it | Monochrome soft white; B1–B3 labels print along the top edge |
| Parameter controls | 8 parameter encoders + SELECT encoder | K1–K3 knobs + push ENCODER | K1, K2, K3 and ENCODER = one row of 4 parameters |
| Row / list navigation | UP/DOWN actions | −/+ buttons (SHIFT = undo/redo) | −/+ move the active row, or up and down lists |
| Modifier | CTRL | SHIFT | Same job |
| Clear and copy | CLEAR, COPY | ERASE (SHIFT = COPY, printed) | Same jobs: hold + target to clear; SHIFT + ERASE to copy and paste |
| Action buttons | 4 (△ □ ⬡ ○) | none | Bottom pad row, pressure-sensitive |
| Device buttons | 5 | none | A pad row in Track view |
| Pads | none | 16 RGB, velocity + poly aftertouch, banks A–H | Navigation, actions, scenes, playing |
| Fader | none | 1 | Focused track level by default |

## Every label, mapped

| MPC label | SHIFT label | CHISEL function | S-4 equivalent | Fit |
| --- | --- | --- | --- | --- |
| **SAMPLE** | INPUT CONFIG | **Track view**: device pages | TRACK + device buttons | good |
| **SEQ** | STEP EDIT | **Scene view**: 16 scenes per bank, 128 total. SHIFT = Step edit | SCENE | good |
| **PAD FX** | FLEX BEAT | **Perform view**: pressure macros; B1 latches, as in Akai's own Pad FX | PERFORM | exact |
| **KNOB FX** | FX SELECT | **Mod view**: tap for the modulators, hold + turn a knob to map. SHIFT = modulator type | MOD | exact |
| **MUTE** | UNMUTE ALL | **Mix view**: levels, DJ filters, launch and mute per track | MIX | good |
| **16 LEVELS** | TYPE | **Keys view**: play the focused track's source from the pads. SHIFT = scale or tuning table | (MIDI keyboard) | good |
| **CHOP** | NOTE ON | Slice a STREAM or LOOPER sample to 16 pads for Keys | none | exact |
| **LOOP** | REVERSE | Loop on/off for the focused source; SHIFT = reverse | REVERSE action | exact |
| **SHIFT** | | Hold for secondary functions. Tap alone to toggle HELP | CTRL | exact |
| **ERASE** | COPY | Hold + parameter, insert, track or scene to clear it. SHIFT + ERASE copies; again on the target pastes | CLEAR, COPY | exact |
| **SAMPLE SELECT** | SAVE SAMPLE | Sample browser into the focused source; SHIFT saves the buffer | LOAD action | exact |
| **NOTE REPEAT** | (triplet) | The focused track's ARP, which defaults to plain note repeat; SHIFT swaps straight and triplet | none | exact |
| **TAP TEMPO** | METRO | Tap tempo; hold + ENCODER sets BPM | SELECT encoder | exact |
| **PAD BANK** | (previous bank) | Scene banks A–H; in Keys, octave or tuning period | scene list | good |
| **B1 B2 B3** | | Page and function buttons; the job prints on screen above each | tap device again, CTRL + device | exact |
| **K1 K2 K3** | (fine) | Columns 1–3 of the active row | parameter encoders | exact |
| **ENCODER** | (fine) | Column 4 of the active row; scrolls lists; push to pick a parameter's mode | SELECT + 4th encoder | good |
| **− / +** | UNDO / REDO | Move the active row; previous / next in lists and scenes | UP / DOWN actions | exact |
| **FADER** | | A job per view: track level, scene morph, macro, mod depth (or a SEQ step), main level, APX, step velocity, list scroll in Project and Samples ([Navigation](04-navigation.md#the-fader)). SHIFT + PAD 9 pins it | none | exact |
| **SAMPLE RECORD** | RECALL | Record into the focused LOOPER or STREAM; SHIFT grabs the last 25 s of input | RECORD action | exact |
| **SEQ RECORD** | RECALL | Record the sequencer: pads write notes, knob moves write locks. SHIFT records the main output to a file | CTRL + PLAY/STOP | good |
| **PLAY** | CONTINUE | Start all four tracks in sync | PLAY/STOP | exact |
| **STOP** | | Stop; twice stops all audio | PLAY/STOP | exact |

## SHIFT + pad, using the printed pad labels

Every pad has a function printed under it. CHISEL keeps the word and points it at the nearest S-4 idea.

| Pad | Printed label | CHISEL |
| --- | --- | --- |
| 1 | FULL LEVEL | Fixed velocity in Keys and Step |
| 2 | HALF SEQ | Halve the Step pattern length |
| 3 | DOUBLE SEQ | Double the Step pattern length |
| 4 | COUNT-IN | Count-in before SAMPLE RECORD |
| 5 | COMPRESSOR | Main bus compressor (Mix page 2) |
| 6 | HALF SPEED | Focused LOOPER or STREAM at half speed |
| 7 | DOUBLE SPEED | Focused LOOPER or STREAM at double speed |
| 8 | MIDI CONFIG | MIDI channel per track, program-change scene launch |
| 9 | FADER | Pin the fader to one target in every view (track level, device WET, main level or a macro); again to unpin |
| 10 | REC QUANTIZE | Scene launch quantize |
| 11 | RESAMPLE | What the focused LOOPER or STREAM records from: the input, another track (before its fader) or the main mix |
| 12 | SONG | Scene chain list |
| 13 | TRIM SAMPLE | STREAM start and length |
| 14 | TIME CORRECT | STREAM tempo mode: stretch |
| 15 | WARP | GRAINS spray mode: warp |
| 16 | PROJECT | Project view, including CONFIG |

## What's left without a label

Only one S-4 function has no MPC label that fits: **TEMP**. It lives on pad 8 in Track view, and the screen names it. COPY turned out to be printed under ERASE, so it moved there. Track ROUTE moved to B3 in Mix view, next to the levels it affects. I'd rather have one honest pad label than bend PAD BANK or NOTE REPEAT into something they don't say.

The same rule works the other way: **SHIFT + pad always does what's printed under the pad**, in every view. On the S-4, CTRL + a device button opens the device list and CTRL + COPY pastes. On CHISEL those would collide with the printed pad labels (SHIFT + pad 9 is FADER, SHIFT + pad 7 is DOUBLE SPEED), so the device list moves to B3, COPY and paste move to SHIFT + ERASE (where COPY is printed), scene lock moves to B2, and TEMP becomes a toggle.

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
