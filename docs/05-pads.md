# 05 · Pads

Grids list the **top row first** (pads 13–16), the way you see the hardware. Pad 1 is bottom-left.

## Pad lighting

Track colors follow the S-4's action shapes: △ blue `#56B4E9`, □ yellow `#F0E442`, ⬡ green `#009E73`, ○ reddish purple `#CC79A7`. They're Okabe-Ito colors, so they stay distinct for color-blind players.

**Red means recording, and nothing else.** No track or state uses red, so a red light or red text always means something is being recorded: SEQ RECORD armed, a LOOPER or STREAM recording, or the main output being captured. Track ○ was vermillion until I gave red that job; it's reddish purple now, still from the Okabe-Ito set.

| Look | Meaning |
| --- | --- |
| **Full** | Focused, selected or playing |
| **Mid** | Active, not focused |
| **~15%** | Bypassed, muted or empty |
| **White** | Pressure-sensitive (actions, macros) |
| **Dim white** | Utility |

State is carried by brightness, never by hue alone. The firmware should expose exactly three brightness tiers so they stay distinct in daylight.

## TRACK · SAMPLE

| | Col 1 | Col 2 | Col 3 | Col 4 |
| --- | --- | --- | --- | --- |
| **13–16** | △ Track 1 | □ Track 2 | ⬡ Track 3 | ○ Track 4 |
| **9–12** | Lane 1: SOURCE | Lane 2 | Lane 3 | Lane 4 |
| **5–8** | Lane 5 | Lane 6 | Lane 7 | TEMP |
| **1–4** | Action △ | Action □ | Action ⬡ | Action ○ |

- Lane pads show the track's lane in order. The default lane is SOURCE, GRAINS, RESONATOR, DRIVE, ECHO, then two **+ ADD** pads for inserts. In the default project every track's core effects start bypassed.
- Tap opens a device, tap again flips to page 2. B3 opens the device list. ERASE + pad removes an insert or bypasses a core effect. Hold + −/+ (or B2 MOVE, then −/+) moves an effect.
- Bypassed devices light at the lowest tier. **+ ADD** pads are dim white.
- TEMP is a toggle (tap on, tap off). COPY is SHIFT + ERASE, where it's printed.
- SHIFT + any pad does what's printed under it (FULL LEVEL, HALF SEQ … PROJECT), never a view-specific job.
- The lane wraps from pad 12 to pad 5, following reading order.
- Action pads follow the focused device, as the S-4's action buttons do. Pressure sets depth where the action has one.

### Action pads per device

| Device | △ | □ | ⬡ | ○ |
| --- | --- | --- | --- | --- |
| STREAM | LOAD | FREEZE | REVERSE | RECORD |
| LOOPER | LOAD | REVERSE | MONITOR | REC / OVERDUB |
| SAMPLER | LOAD | LOOP MODE | — | TRIG |
| STRETCH | LOAD | FREEZE | REVERSE | TRIG |
| STRIKE | VOICE | STEP | FILL | TRIG |
| LATTICE | MODEL | TUNING | HOLD | TRIG |
| WAVETABLE | TABLE | TUNING | HOLD | TRIG |
| SWARM | TABLE | TUNING | HOLD | TRIG |
| GRAINS | LOCK | — | — | — |
| RESONATOR | — | — | — | — |
| DRIVE | — | — | — | — |
| ECHO | CLEAR | — | — | FREEZE |
| Insert effects | — | — | — | — |

## SCENE · SEQ

| | Col 1 | Col 2 | Col 3 | Col 4 |
| --- | --- | --- | --- | --- |
| **13–16** | Scene 13 | 14 | 15 | 16 |
| **9–12** | 9 | 10 | 11 | 12 |
| **5–8** | 5 | 6 | 7 | 8 |
| **1–4** | Scene 1 | 2 | 3 | 4 |

PAD BANK A–H adds 16 per bank, so bank C pad 1 is scene 33. Full = playing, mid = cued or chained, 15% = empty.

## PERFORM · PAD FX

| | Col 1 | Col 2 | Col 3 | Col 4 |
| --- | --- | --- | --- | --- |
| **13–16** | P-mod △ | P-mod □ | P-mod ⬡ | P-mod ○ |
| **9–12** | Macro 5 | Macro 6 | Macro 7 | Macro 8 |
| **5–8** | Macro 1 | Macro 2 | Macro 3 | Macro 4 |
| **1–4** | Action macro △ | □ | ⬡ | ○ |

## MOD · KNOB FX

| | Col 1 | Col 2 | Col 3 | Col 4 |
| --- | --- | --- | --- | --- |
| **13–16** | SEQ | PERFORM group | SCENE group | MIX group |
| **9–12** | WAVE | RANDOM | FOLLOW | ADSR |
| **5–8** | △ Track 1 | □ Track 2 | ⬡ Track 3 | ○ Track 4 |
| **1–4** | Mod △ | Mod □ | Mod ⬡ | Mod ○ |

The bottom row mirrors the S-4, where modulators are picked with the action buttons. Row 5–8 only applies to the TRACK group.

## MIX · MUTE

| | Track 1 | Track 2 | Track 3 | Track 4 |
| --- | --- | --- | --- | --- |
| **13–16** | Select | Select | Select | Select |
| **9–12** | Launch | Launch | Launch | Launch |
| **5–8** | Mute | Mute | Mute | Mute |
| **1–4** | Monitor | Monitor | Monitor | Monitor |

## KEYS · 16 LEVELS

LATTICE in 19-EDO, root C (degree 0 at pad 1):

| | Col 1 | Col 2 | Col 3 | Col 4 |
| --- | --- | --- | --- | --- |
| **13–16** | 12 | 13 | 14 | 15 |
| **9–12** | 8 | 9 | 10 | 11 |
| **5–8** | 4 | 5 | 6 | 7 |
| **1–4** | **0** | 1 | 2 | 3 |

Degrees that land on a period (0, 19, 38…) light full. STRIKE uses pads 1–8 for voices and 9–16 for the same voices accented.

On LOOPER and STREAM the pads are where the loop is: pad 8 (or 16, for VELOCITY) is mid, as it was before, and the one it's on now is full.

## STEP · SHIFT + SEQ

The screen shows the whole pattern (or every STRIKE voice) while the pads hold one page. Pads 1–16 are the 16 steps on the current page, read left to right, bottom to top like the pad numbers; PAD BANK shows the next 16 (up to 64). Full = accented, mid = on, low = off, low white = a trigless lock, dark = past the end; the playing step is white. Tap to toggle; hold a pad and turn a knob to lock. B1 picks the voice (STRIKE), B2 opens GEN, SHIFT + B2 accents the next step tapped, B3 is FILL. On the GEN page the pads still hold steps: hold one and turn a knob to lock a GEN setting on it. SHIFT + B3 there is PRINT. On STREAM and LOOPER the pads stay dark: they take no steps.

When a SEQ modulator's STEPS are open in Mod view, all 16 pads are its values instead: velocity sets each one.
