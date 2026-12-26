# 02 · Hardware and labels

What's printed on the MPC Sample is what you get. **A button does what's printed on it, and with SHIFT held it does what's printed under it.** Where Akai's software does the same job, your hands already know it. Where MAGPIE does something Akai's doesn't, the screen says so.

This page is the list of labels. For where each control is, there's [Where everything is](12-the-panel.md).

## Every button

These go down the left side first, then the right.

| Printed on it | What it does | Printed under it | With SHIFT |
| --- | --- | --- | --- |
| **SAMPLE** | **SOUND**: play and shape the track | INPUT CONFIG | Which input, and how loud |
| **SEQ** | **STEPS**. Press again for **SCENES**. Hold it to jump to a scene | STEP EDIT | One step in detail, with no holding |
| **PAD FX** | **PERFORM**: effects you play with the pads | FLEX BEAT | Repeats, reverse, half speed, tape stop and gate, on the whole mix |
| **KNOB FX** | **EFFECTS**: the track's chain, and what moves it | FX SELECT | Swap the effect you're on |
| **PAD BANK** | The next track. In SCENES, the next bank | | The one before |
| **ERASE** | Hold it, then touch what should go | COPY | Copy, then again to paste |
| **NOTE REPEAT** | The arp, which starts as a plain repeat | TRIPLET | Straight or triplet |
| **CHOP** | Slices of a sample on the pads | NOTE ON | Whether a slice stops when you let go |
| **MUTE** | **MIX**: levels, mutes, and the whole mix's tone | UNMUTE ALL | Bring everything back |
| **LOOP** | Loops a sample. On anything else, opens **RECORD**, and again presses to tape | REVERSE | Plays it backwards |
| **16 LEVELS** | The pads as a scale | TYPE | A scale, sixteen strengths, or sixteen pitches |
| **SAMPLE SELECT** | **BROWSE**: files on the card | SAVE SAMPLE | Save the track's sample |
| **TAP TEMPO** | Tap the speed, or hold it and turn the ENCODER | METRO | The click, count-in and recording |
| **− and +** | Back and on, like the ENCODER | UNDO and REDO | Undo and redo |
| **SAMPLE RECORD** | **RECORD** into a track, and tape | RECALL | The last 25 seconds of input |
| **SEQ RECORD** | Record your playing as steps | RECALL | Record what you hear to a file |
| **STOP** | Stop. Again to silence everything | | Hold for a second to go back to Akai's software |
| **PLAY** | Play from the top | CONTINUE | Play from where it stopped |

**B1, B2 and B3**, the buttons above the screen, have nothing printed on them. Their jobs change, and the screen writes each one right under its button.

## Every pad, with SHIFT

Each pad has a job printed under it too. Pad 1 is bottom left, and they count to the right and then up.

| Pad | Printed | What it does |
| --- | --- | --- |
| **Bottom row** | | |
| 1 | FULL LEVEL | Every hit is full strength, however softly you play |
| 2 | HALF SEQ | Makes the pattern half as long |
| 3 | DOUBLE SEQ | Makes it twice as long |
| 4 | COUNT-IN | A bar of clicks before recording |
| **Second row** | | |
| 5 | COMPRESSOR | More or less compression on the whole mix |
| 6 | HALF SPEED | STREAM or LOOPER at half speed |
| 7 | DOUBLE SPEED | At double speed |
| 8 | MIDI CONFIG | MIDI, and how the knobs take over |
| **Third row** | | |
| 9 | FADER | Picks the fader's job |
| 10 | REC QUANTIZE | Recording puts notes on the steps, or keeps your timing |
| 11 | RESAMPLE | Records the main mix into a track |
| 12 | SONG | Puts scenes in order |
| **Top row** | | |
| 13 | TRIM SAMPLE | Where a sample starts and how long it is |
| 14 | TIME CORRECT | Puts every note back on its step |
| 15 | WARP | STREAM or STRETCH follows the tempo |
| 16 | PROJECT | Save and load |

**You don't have to remember any of these, or reach for a pad.** They're all in the **MENU** by name: hold SHIFT and push the ENCODER.

## Without the pads

Nothing is only on the pads. The ENCODER, its push, the three buttons above the screen and SHIFT get you everywhere. I have two reasons. Pads are hard work for some hands, and MAGPIE may move to other hardware one day that doesn't have sixteen of them.

## What MAGPIE doesn't do

- **Akai's Knob FX plugins.** They need Akai's own app, and MAGPIE runs in its place. The list of effects names them so you know.
- **SD CARD ACCESS over USB.** That's Akai's app too. Hold SHIFT and STOP for a second, and use it there.
- **The 5 V SYNC OUT.** I haven't found it from Linux yet. MIDI clock and MTC both work, in and out.
- **Usage Monitor.** MIX has MAGPIE's own reading of the processing power on its MAIN page.

## Physical layout

Two things about the panel shaped everything:

1. **The ENCODER isn't in line with K1, K2 and K3.** It's to the right of the pads, lower down. So it isn't a fourth knob. Each page has three columns, one for each knob, and the ENCODER moves you around.
2. **B1 to B3 sit right above the screen.** So their names go along the screen's top edge, as close to them as they can be.

Underneath, the whole panel is one small chip that speaks MIDI to the Linux computer inside. Pads send how hard they're hit and pressed. The knobs and the fader send where they are, and the ENCODER only sends which way it moved. [Building it](11-building.md#the-controls-in-magpies-terms) has the table, and everything specific to this panel is in one file, `src/hal/surface.cpp`.
