# 06 · Screen

This page is for reading the screen, and for the thinking behind it. If you'd rather hear it, MAGPIE can [say what's on its screen](09-accessibility.md#hearing-the-screen).

## What's where

Every screen has the same five parts, from top to bottom. Once you've read one, you can read them all.

![SOUND for STRIKE on the 320 × 240 screen, showing the five parts from top to bottom](img/start-01-home.png)

| Part | What it says | Why it's there |
| --- | --- | --- |
| **The top line** | The track's shape and number, the screen, the page, the processing power in use, and how loud it is | Where you are, at a glance |
| **Three button names** | What B1, B2 and B3 do now | The buttons are right above them |
| **A picture** | What the sound or effect is doing | It helps, but you never need it. Everything in it is also a number |
| **Six settings** | Two rows of three. The highlighted row is the one the knobs turn | There are three knobs in a row, so there are three across. SHIFT goes to the second row |
| **The bottom line** | What the pads do here | It changes with the screen |

## Black and white, on purpose

The panel can show color. MAGPIE draws in soft white on black, and leaves color to the pads. That way nothing on the screen can depend on color. Shapes, words and brightness do the work: △ □ ⬡ ○ for tracks, and light on dark flipped round for whatever's active.

**There's one exception. Red means recording.** It shows as a red dot and the word REC, in the top right corner. It's never the only sign, because the word is there and the button lights up too.

| Name | Value | Used for |
| --- | --- | --- |
| Background | `#0A0A0A` | Everything |
| Ink | `#E9E6DC` | Values, names that are active, lines. 15.9:1 against the background |
| Dim | `#9D9B95` | Labels and anything secondary. 7.1:1 |
| Faint | Ink at 22% | Rules and empty places. Never text |
| Record | `#FF6B5E` | Recording only. 7.1:1 |

All text is 7:1 or better, which is the strictest level in WCAG (AAA). It's a small screen, and people use it in bad light.

The white is a little warm because pure white glows on a small LCD, and it's harsh at night.

## Type

- **Values** are at least 18 pixels, bold.
- **Labels** are at least 11 pixels, in capitals, and no longer than 8 characters.
- **Everything is monospaced**, so a column stays lined up with the knob under it.

If that's too small, **TEXT SIZE: LARGE** doubles it. It's in the MENU, under TEXT AND TOUCH.

## The pictures

Each sound and effect draws what it's doing, in lines.

| Device | Picture |
| --- | --- |
| STREAM, SAMPLER, STRETCH | The waveform, with marks for where it starts and ends, and where it is now |
| LOOPER | The loop, with a moving head |
| STRIKE | A column for each drum, with a box round the one you're changing |
| WAVETABLE | One wave solid and the other dim, with a marker for how far through its table each one is |
| SWARM | The main wave, with its detuned copies around it |
| LATTICE | The notes of the tuning as marks, with the ones playing raised |
| GRAINS | The last 4 seconds, with the part grains are taken from picked out |
| RESONATOR | A bar for each band |
| DRIVE | How it bends the wave |
| ECHO | Each repeat, getting quieter |
| Other effects | A small picture of what they do: a filter's slope, an EQ's curve, a gate's pattern |

**ENVELOPE draws your sound behind the line.** Bright is what you'll hear, and faint is what the envelope takes away.

![ENVELOPE for LATTICE: a bell shape over the engine's waveform](img/start-14-envelope.png)

Other screens use that space too: a grid of scenes, sixteen steps, a meter for each track, or a bar for each pad effect.

## HELP

HELP is the first line of the MENU (hold SHIFT and push the ENCODER). It draws the panel, outlines the controls that do something here, and fills in the one you touched, with its name and job underneath.

![HELP: a drawing of the panel with K2 filled, and what K2 does](img/start-35-help.png)

## If it's hard to say, it's hard to read

Every screen can also be a sentence, for speech. Writing those turned out to be a good test. When a page was hard to put into words, it was nearly always hard to read as well, and I changed the page.

## For the curious

The screen is 320 by 240 pixels and can show about 20 full pictures a second, so MAGPIE only redraws what changed ([more](11-building.md#the-hardware-for-real)). The label lengths are checked by `tools/build_map.py`, so a name that won't fit never gets as far as the unit.
