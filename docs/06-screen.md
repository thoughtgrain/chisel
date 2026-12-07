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

Ink on background is 15.9:1 and Dim is 7.1:1, so every piece of text clears the 7:1 (AAA) bar I'm holding the small screen to. Faint is 1.75:1, so it's for decoration only, never text. Values are always full ink.

Red is reserved so it can't be misread. Whenever anything is recording (SEQ RECORD armed, a LOOPER or STREAM taking input, the main output being captured) a red dot and REC appear at the top right, the pads involved turn red, and nothing else on the panel is ever red. It's never the only signal: the word REC and the SEQ RECORD and SAMPLE RECORD lights say the same thing.

The soft white matters. Pure `#FFFFFF` on black blooms on small LCDs and reads harsh at night. A slightly warm white keeps strokes crisp.

## Zones

The panel is 320 × 240 (confirmed; see [Building it](11-building.md#the-hardware-for-real)). It's a colour SPI panel that refreshes about 20 full frames a second, so the renderer redraws only what changed.

```
┌──────────────────────────────────────────────┐
│ △1 TRACK · GRAINS 1/2            92.0  ▮▮▮▯  │ status, 20 px
│   PAGE 1        PAGE 2        DEVICES        │ B1 B2 B3, 20 px
│                                              │
│          (device picture, line art)          │ visual, 90 px
│                                              │
│▌PITCH▐ ▌RATE ▐ ▌SIZE ▐ ▌CONTOUR◎▐            │ active row, inverted
│ +0      1/16    42      50                   │
│ SCAN    SPRAY   PATTERN WET                  │ params, 90 px
│ STRETCH 20      0       60                   │
│ △ LOCK   □ —    ⬡ —     ○ —                  │ action pads, 20 px
└──────────────────────────────────────────────┘
```

| Zone | Holds | Why it's there |
| --- | --- | --- |
| Status | Track shape + number, view, device, page n/2, tempo, output meter | Where you are, at a glance |
| B labels | What B1, B2, B3 do right now | The buttons sit directly above the display, so their labels go along the top edge |
| Visual | The device's picture in line art | Context only; nothing in it is needed to operate the device |
| Params | 2 rows × 4. The active row is inverted, and column 4 carries an ENCODER mark (◎) | The S-4 page, made reachable by four controls |
| Actions | What the 4 bottom-row pads do | The S-4's screen shows its action buttons the same way |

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
| Insert effects | A small picture of the effect type: filter response, EQ curve, modulation sweep, gate pattern, compression curve, stepped crush, decay with taps |
| LATTICE | The tuning table as tick marks across one period, with active notes raised |
| GRAINS | The 4 s buffer's waveform, with the spray region (where grains come from) in full ink and the rest dim, a solid line at the scan position, and the grains as separate blocks on a lane underneath |
| RESONATOR | 48 thin bars, one per band |
| DRIVE | Transfer curve |
| ECHO | Decay envelope with delay taps |

## The lane picture

With **B2 MOVE** on, the visual zone shows the track's lane as a row of boxes in order, with the focused device inverted, so −/+ visibly slide it along. The status bar's right side shows the project's DSP use as a percentage, for example `DSP 71%`.

The device list (B3) shows each choice with its cost on the right, and greys out anything that won't fit in what's left of the budget.

## The help screen

Tapping SHIFT alone turns on HELP (see [Navigation](04-navigation.md#help)). The visual and parameter zones merge into one picture: a line drawing of the panel.

```
┌──────────────────────────────────────────────┐
│ HELP · TRACK                       DSP 71%   │ status
│   PAGE 2        MOVE          DEVICES        │ B labels stay, so B1–B3 can be asked about
│ ┌──┐┌──┐   ○  ○  ○    ┌──┐┌──┐               │
│ └──┘└──┘  ▢ ▢ ▢ ▢     └──┘└──┘    ◎          │ the panel: outlined = has a job here,
│ ┌──┐┌──┐  ▢ ▢ ▣ ▢     ┌──┐┌──┐               │ faint = no job, filled = last pressed
│  ║        ▢ ▢ ▢ ▢     ┌──┐┌──┐               │
│ PAD 11 · LANE 3: GRAINS                      │ name of the control
│ Open the device; tap again for page 2.       │ its job in this view
│ TAP SHIFT TO LEAVE HELP                      │ action zone
└──────────────────────────────────────────────┘
```

Everything is ink on black like the rest of the screen: outlines in Dim, the pressed control filled in full Ink, decoration in Faint. The text underneath uses the same 11 px minimum as labels.

## Other views

| View | Visual zone shows |
| --- | --- |
| SCENE | 4 × 4 scene grid with the bank letter; playing scene inverted, cued scene outlined |
| PERFORM | 8 macro bars in 2 rows matching the param rows |
| MOD | The modulator's shape and its target list with signed amounts |
| MIX | 4 meters with text badges (MUTE, PLAY) |
| KEYS | The note or voice played, large, with its tuning degree |
| STEP | 16 step cells in a row, with the playhead |
