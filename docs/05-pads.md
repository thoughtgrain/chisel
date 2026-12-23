# 05 · Pads

Grids list the **top row first** (pads 13–16), the way you see the hardware. Pad 1 is bottom-left.

## Pad lighting

Track colors follow the S-4's action shapes: △ blue `#56B4E9`, □ yellow `#F0E442`, ⬡ green `#009E73`, ○ reddish purple `#CC79A7`. They're Okabe-Ito colors, so they stay distinct for color-blind players.

**Red means recording, and nothing else.** No track or state uses red, so a red light or red text always means something is being recorded: SEQ RECORD armed, a LOOPER or STREAM recording, or the main output being captured. Track ○ was vermillion until I gave red that job; it's reddish purple now, still from the Okabe-Ito set.

| Look | Meaning |
| --- | --- |
| **Full** | Selected, held or playing |
| **Mid** | In use, or somewhere to find your place from (the root of a scale) |
| **Low** | There, but off, empty or not in use |
| **White** | Not part of the track: a place to add something |

State is carried by brightness, never by hue alone.

## SOUND · SAMPLE

The pads play the track.

| Engine | The pads |
| --- | --- |
| STRIKE | 1–8 the voices, 9–16 the same voices accented |
| LATTICE, WAVETABLE, SWARM, and synths from files | Degrees of the tuning, ROOT on pad 1. Every root is mid |
| SAMPLER | A minor scale; with CHOP, slices |
| STRETCH | Slices, with CHOP |
| STREAM, LOOPER | 16 slices, each a jump of the playhead |
| EMPTY | All white: any of them picks a sound |

## EFFECTS · KNOB FX

The pads play the track, exactly as on SOUND. While KNOB FX is held they're the chain:

| | Col 1 | Col 2 | Col 3 | Col 4 |
| --- | --- | --- | --- | --- |
| **13–16** | Modulator △ | Modulator □ | Modulator ⬡ | Modulator ○ |
| **9–12** | Slot 9 | Slot 10 | Slot 11 | Slot 12 |
| **5–8** | Slot 5 | Slot 6 | Slot 7 | Slot 8 |
| **1–4** | The engine | Slot 2 | Slot 3 | Slot 4 |

Tap a slot to select it, or the white pad after the last one to add an effect. Hold one and tap another to move it there. ERASE + pad removes it. Tap a modulator to edit it; hold it and turn a knob to map it. While a SEQ modulator's STEPS are open, pads 1–12 are its values, and how hard you hit sets each one.

## PERFORM · PAD FX

| | Col 1 | Col 2 | Col 3 | Col 4 |
| --- | --- | --- | --- | --- |
| **13–16** | Action △ | Action □ | Action ⬡ | Action ○ |
| **9–12** | Macro 9 | Macro 10 | Macro 11 | Macro 12 |
| **5–8** | Macro 5 | Macro 6 | Macro 7 | Macro 8 |
| **1–4** | Macro 1 | Macro 2 | Macro 3 | Macro 4 |

Pressure sets a macro. The actions are the engine's own:

| Engine | △ | □ | ⬡ | ○ |
| --- | --- | --- | --- | --- |
| STREAM | LOAD | FREEZE | REVERSE | RECORD |
| LOOPER | LOAD | REVERSE | MONITOR | REC / OVERDUB |
| SAMPLER | LOAD | LOOP MODE | — | TRIG |
| STRETCH | LOAD | FREEZE | REVERSE | TRIG |
| STRIKE | VOICE | STEP | FILL | TRIG |
| LATTICE | MODEL | TUNING | HOLD | TRIG |
| WAVETABLE, SWARM | TABLE | TUNING | HOLD | TRIG |

With SHIFT + PAD FX, **Flex Beat**: pads 1–4 repeat 1/4, 1/8, 1/16 and 1/32, then reverse, half speed, tape stop and gate on 5–8.

## SCENES · SEQ

Pads 1–16 are the scenes of this bank, and PAD BANK A–H has eight of them, so bank C pad 1 is scene 33. Full is playing, mid is stored or cued, low is empty. ERASE + pad clears one.

## MIX · MUTE

| | Track 1 | Track 2 | Track 3 | Track 4 |
| --- | --- | --- | --- | --- |
| **9–12** | Hear the input | Hear the input | Hear the input | Hear the input |
| **5–8** | Solo | Solo | Solo | Solo |
| **1–4** | Mute | Mute | Mute | Mute |

## RECORD · SAMPLE RECORD

Pads 1–4 start and stop recording into that track.

## 16 LEVELS

LATTICE in 19-EDO, root C (degree 0 at pad 1):

| | Col 1 | Col 2 | Col 3 | Col 4 |
| --- | --- | --- | --- | --- |
| **13–16** | 12 | 13 | 14 | 15 |
| **9–12** | 8 | 9 | 10 | 11 |
| **5–8** | 4 | 5 | 6 | 7 |
| **1–4** | **0** | 1 | 2 | 3 |

Degrees that land on a period (0, 19, 38…) light full. STRIKE uses pads 1–8 for voices and 9–16 for the same voices accented.

On LOOPER and STREAM the pads are where the loop is: pad 8 (or 16, for VELOCITY) is mid, as it was before, and the one it's on now is full.

## STEPS · SEQ

The screen shows the whole pattern (or every STRIKE voice) while the pads hold one page. Pads 1–16 are the 16 steps on the current page, read left to right, bottom to top like the pad numbers; B1 shows the next 16 (up to 128). Full = accented, mid = on, low = off, low white = a trigless lock, dark = past the end; the playing step is white. Tap to toggle; hold a pad and turn a knob to lock. −/+ or K1 pick the drum (STRIKE), B2 opens GEN, and SHIFT + B3 is FILL. On the GEN page the pads still hold steps: hold one and turn a knob to lock a GEN setting on it. SHIFT + B3 there is PRINT. On STREAM and LOOPER the pads stay dark: they take no steps.

In **STEP EDIT** (SHIFT + SEQ) the white pad is the step on the screen. Tapping one picks it, and plays it when the sequencer is stopped.
