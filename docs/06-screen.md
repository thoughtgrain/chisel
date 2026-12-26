# 06 · Screen

The screen is **monochrome: soft white on black**, like an Elektron box, with one exception: **red means recording**, and it's the only colour that ever appears. Color otherwise stays on the pads, where it marks tracks. On screen, meaning comes from shapes (△ □ ⬡ ○ for tracks and modulators), inverted text (the active row), and three ink levels.

## Palette

| Token | Value | Use |
| --- | --- | --- |
| Background | `#0A0A0A` | Everything |
| Ink | `#E9E6DC` | Values, active labels, lines |
| Dim | ink at 66% (`#9D9B95`) | Labels, inactive pages, secondary info |
| Faint | ink at 22% | Rules, empty slots, the track of a bar; never text |
| Record | `#FF6B5E` | Recording only: the REC mark in the status bar, a LOOPER or STREAM being written. 7.1:1, so it passes the same bar as text |

Ink on background is 15.9:1 and Dim is 7.1:1, so every piece of text clears the 7:1 (AAA) bar set for the small screen. Faint is 1.75:1, so it's for decoration only, never text. Values are always full ink.

Red is reserved so it can't be misread. Whenever anything is recording (SEQ RECORD armed, a LOOPER or STREAM taking input, the main output being captured) a red dot and REC appear at the top right, the pads involved turn red, and nothing else on the panel is ever red. It's never the only signal: the word REC and the SEQ RECORD and SAMPLE RECORD lights say the same thing.

The soft white matters. Pure `#FFFFFF` on black blooms on small LCDs and reads harsh at night. A slightly warm white keeps strokes crisp.

## Zones

The panel is 320 × 240 (confirmed; see [Building it](11-building.md#the-hardware-for-real)). It's a colour SPI panel that refreshes about 20 full frames a second, so the renderer redraws only what changed.

![SOUND for STRIKE on the 320 × 240 screen, showing the five zones from top to bottom](img/start-01-home.png)

| Zone | Holds | Why it's there |
| --- | --- | --- |
| Status, 20 px | The track's shape and number, the screen, the device, page n of m, DSP use, output meter | Where you are, at a glance |
| B labels, 20 px | What B1, B2 and B3 do right now | The buttons sit directly above the display, so their labels go along its top edge |
| Picture, 90 px | What the sound or effect is doing, in line art | It helps, and nothing in it is needed: every value is also a number |
| Settings, 90 px | Two rows of three. The row the knobs turn is inverted | K1–K3 are three knobs in a row, so the page is too. SHIFT moves them to the second row |
| The pads, 20 px | What the pads do here | They change with the screen |

## Type

- Values: at least 18 px, bold monospace.
- Labels: at least 11 px, monospace caps, at most 8 characters. Values: at most 6 characters, abbreviated Elektron-style where needed (STRTCH, SLNDRO, BP-13). Both limits are enforced in `tools/build_map.py`.
- No proportional type on the device. Monospace keeps columns aligned with the controls under them.

## Device pictures

All line-drawn in ink, with no fills beyond 22% faint:

| Device | Picture |
| --- | --- |
| STREAM, SAMPLER, STRETCH | Waveform with start/length brackets and playhead |
| LOOPER | Waveform loop with a rotating head position |
| STRIKE | 8 voice columns; the selected voice outlined; the APX amount as a small stepped bar |
| WAVETABLE | Oscillator A's wave drawn solid and B's dim, crossfaded by BLEND, with a marker for each table position |
| SWARM | The main wave in full ink with the detuned copies drawn around it, as many as SWARM is set to; NOISE shows as grain over the lines |
| The other effects | A small picture of the effect type: filter response, EQ curve, modulation sweep, gate pattern, compression curve, stepped crush, decay with taps |
| LATTICE | The tuning table as tick marks across one period, with active notes raised |
| GRAINS | The 4 s buffer's waveform, with the spray region (where grains come from) in full ink and the rest dim, a solid line at the scan position, and the grains as separate blocks on a lane underneath |
| RESONATOR | A thin bar for each band |
| DRIVE | Transfer curve |
| ECHO | Decay envelope with delay taps |

## The envelope

ENVELOPE's picture has the sound itself behind the line: faint is the whole of it, brighter is what the envelope leaves, and the dotted line is where the pad is let go.

![ENVELOPE for LATTICE: a bell shape over the engine's waveform](img/start-14-envelope.png)

## The chain

Hold a slot in EFFECTS and the picture becomes the chain, as a row of boxes with this one inverted, so a move can be aimed. The list of effects greys out anything that won't fit in what's left.

## The help screen

The first thing in the MENU is HELP. The picture and settings zones become one drawing of the panel: controls with a job here are outlined, the one you pressed is filled, and its name and job are underneath.

![HELP: a drawing of the panel with K2 filled, and what K2 does](img/start-35-help.png)

## In words

Everything above is also available as speech ([Accessibility](09-accessibility.md#hearing-the-screen)). Writing the screen as a sentence turned out to be a good test of it: if a page is hard to say, it's usually hard to read.

## Other views

| View | Visual zone shows |
| --- | --- |
| SCENES | 4 × 4 scene grid with the bank letter; playing scene inverted, cued scene outlined |
| PERFORM | 12 bars, one a pad, each with its effect's name |
| EFFECTS, MODS | The modulator's shape and its target list with signed amounts |
| MIX | 4 meters with text badges (MUTE, SOLO) |
| 16 LEVELS | The note or voice played, large, with its tuning degree |
| STEPS | The sixteen on the pads: a synth's notes at their pitch, or all eight STRIKE drums by name. Past sixteen, the whole pattern in a strip above |
