# 05 · Pads

Grids list the **top row first** (pads 13–16), the way you see the hardware. Pad 1 is bottom-left.

## Pad lighting

Track colors follow the S-4's action shapes: △ blue `#56B4E9`, □ yellow `#F0E442`, ⬡ green `#009E73`, ○ reddish purple `#CC79A7`. They're Okabe-Ito colors, so they stay distinct for color-blind players.

**Red means recording, and nothing else.** No track or state uses red, so a red light or red text always means something is being recorded: SEQ RECORD armed, a LOOPER or STREAM recording, or the main output being captured. Track ○ was vermillion before red got that job; it's reddish purple now, still from the Okabe-Ito set.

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
| SAMPLER | A minor scale, or the one picked in 16 LEVELS; with CHOP, slices |
| STRETCH | Slices, with CHOP |
| SLICER | The pieces in order, every fourth one mid. A dark pad has no piece |
| SHUFFLE | Hold one to stick on that piece, lean to stutter faster |
| MOSAIC | Dark to bright, or however SORT says |
| CRUMBS | The pieces in order. Hold one, and lean to scatter it |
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

Tap a slot to select it, or the white pad after the last one to add an effect. Hold one and tap another to move it there. ERASE + pad removes it. Three is the most. Tap a modulator to edit it; hold it and turn a knob to map it. While a SEQ modulator's STEPS are open, pads 1–12 are its values, and how hard you hit sets each one.

## PERFORM · PAD FX

| | Col 1 | Col 2 | Col 3 | Col 4 |
| --- | --- | --- | --- | --- |
| **13–16** | Action △ | Action □ | Action ⬡ | Action ○ |
| **9–12** | Effect 9 | Effect 10 | Effect 11 | Effect 12 |
| **5–8** | Effect 5 | Effect 6 | Effect 7 | Effect 8 |
| **1–4** | Effect 1 | Effect 2 | Effect 3 | Effect 4 |

Press harder for more. What they are is up to the set, which B3 picks. CLASSIC, for one, is grains, pitch, resonator, drive; delay, feedback, spray, ringing; scatter, more feedback, crush, reverb. The actions are the engine's own:

| Engine | △ | □ | ⬡ | ○ |
| --- | --- | --- | --- | --- |
| STREAM | LOAD | FREEZE | REVERSE | RECORD |
| LOOPER | LOAD | REVERSE | MONITOR | REC / OVERDUB |
| SAMPLER | LOAD | LOOP MODE | — | TRIG |
| STRETCH | LOAD | FREEZE | REVERSE | TRIG |
| STRIKE | DRUM | STEP | FILL | TRIG |
| LATTICE | MODEL | TUNING | HOLD | TRIG |
| WAVETABLE, SWARM | TABLE | TUNING | HOLD | TRIG |

With SHIFT + PAD FX, **Flex Beat**: pads 1–4 repeat 1/4, 1/8, 1/16 and 1/32, then reverse, half speed, tape stop and gate on 5–8.

## SCENES · SEQ

Pads 1–16 are the scenes of this bank, and PAD BANK A–H has eight of them, so bank C pad 1 is scene 33. Full is playing, mid is stored or cued, low is empty. ERASE + pad clears one. From any other screen, hold SEQ and the pads are these.

## MIX · MUTE

| | Track 1 | Track 2 | Track 3 | Track 4 |
| --- | --- | --- | --- | --- |
| **9–12** | Hear the input | Hear the input | Hear the input | Hear the input |
| **5–8** | Solo | Solo | Solo | Solo |
| **1–4** | Mute | Mute | Mute | Mute |

## RECORD · SAMPLE RECORD

Pads 1–4 start and stop recording into that track.

## 16 LEVELS

The pads go up the [scale](04-navigation.md#scales) picked on K2, with the root lit full. LYDIAN from F, for example, puts F on pads 1, 8 and 15. With CHROMATIC they're every degree of the tuning. LATTICE in 19-EDO, root C (degree 0 at pad 1):

| | Col 1 | Col 2 | Col 3 | Col 4 |
| --- | --- | --- | --- | --- |
| **13–16** | 12 | 13 | 14 | 15 |
| **9–12** | 8 | 9 | 10 | 11 |
| **5–8** | 4 | 5 | 6 | 7 |
| **1–4** | **0** | 1 | 2 | 3 |

Degrees that land on a period (0, 19, 38…) light full. STRIKE uses pads 1–8 for voices and 9–16 for the same voices accented.

On LOOPER and STREAM the pads are where the loop is: pad 8 (or 16, for VELOCITY) is mid, as it was before, and the one it's on now is full.

## STEPS · SEQ

Pads 1–16 are the 16 steps on the current page, read left to right, bottom to top like the pad numbers. −/+ show the 16 before or after (up to 128).

| Pad | The step |
| --- | --- |
| Dark | Empty, or past the end |
| Track color, full | Plays |
| Track color, low | A longer note is still sounding |
| White, low | Another drum plays here, or only a setting changes |
| White, full | Held or picked, or the one playing. Mid when what's playing there is nothing |
| Red | Being recorded |

Tap to add or take away. Hold one and turn a knob to change only that step; hold one and tap a later one, and its note lasts until there. With SAMPLE held, or SEQ RECORD on, the pads play the sound instead, and light as they do on SOUND. In **STEP EDIT** and **VALUES** a pad picks a step, and plays it when the sequencer is stopped. On the GEN page the pads still hold steps: hold one and turn a knob to lock a GEN setting on it. On STREAM and LOOPER the pads stay dark: they take no steps.
