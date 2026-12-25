# 03 · Architecture

Four parallel stereo tracks, summed through a mixer. Each track is a **lane**: a source, then effects, in an order you can change. Every lane starts as the same fixed chain, SOURCE → GRAINS → RESONATOR → DRIVE → ECHO, which is the shape of the S-4 with plain names. From there you can move the four core effects around and add up to two more.

```mermaid
flowchart LR
  subgraph T1["Track △1 · default lane"]
    direction LR
    M["SOURCE<br/>STREAM · LOOPER · SAMPLER · STRETCH<br/>SLICER · SHUFFLE · MOSAIC<br/>STRIKE · LATTICE<br/>WAVETABLE · SWARM"] --> G["GRAINS"] --> F["RESONATOR"] --> C["DRIVE"] --> S["ECHO"] -.-> I["+ up to 2<br/>insert effects<br/>anywhere after<br/>the source"]
  end
  T2["Track □2 · own lane"]
  T3["Track ⬡3 · own lane"]
  T4["Track ○4 · own lane"]
  T1 --> X["MIX<br/>level · DJ filter · pan"]
  T2 --> X
  T3 --> X
  T4 --> X
  X --> O["MAIN<br/>compress · level"]
```

## The lane

| Rule | Why |
| --- | --- |
| The source is always first | Everything else processes it |
| GRAINS, RESONATOR, DRIVE and ECHO are always in the lane. They can be moved and bypassed, not removed | The fixed chain stays the starting point, so a new track is never a blank page |
| Up to 2 insert effects from the [effects library](07-devices.md#effects-library) go anywhere after the source | Enough to shape a track without unpredictable CPU |
| At most 8 positions: the engine, a second sound if there is one, 4 core effects and 2 more | They fit pads 1–12 in EFFECTS with room to spare |
| A device keeps its settings, modulation and macro mappings when it moves | Reordering is safe to try mid-performance |

A new project has one sound: STRIKE on track 1, with a beat. Tracks 2–4 start EMPTY, and every core effect starts bypassed:

```
Track △1  STRIKE → GRAINS (off) → RESONATOR (off) → DRIVE (off) → ECHO (off)
Track □2  EMPTY  → GRAINS (off) → RESONATOR (off) → DRIVE (off) → ECHO (off)
```

An earlier version had a sound, three effects and a pattern on every track, and that was a wall of sound the moment you pressed PLAY. Now PLAY gives one drum beat. On an empty track, tapping any pad (or B3 ENGINE on SOUND) opens the list of sounds, and you add them one at a time. Switching an effect on is how you hear what it does. Two lanes to try from there: SAMPLER → EQ → GRAINS → DRIVE → REVERB, with an EQ before the granular stage and a hall REVERB in place of ECHO; or LATTICE → GRAINS → RESONATOR → ECHO → EQ, with an EQ at the very end.

Switching the source to a different device keeps the old device's settings, as on the S-4, so you can flip between LOOPER and STRIKE and come back to where you were.

## Devices

| Slot | Devices | Notes |
| --- | --- | --- |
| SOURCE | STREAM, LOOPER, SAMPLER, STRETCH, **SLICER**, **SHUFFLE**, **MOSAIC**, **STRIKE**, **LATTICE**, **WAVETABLE**, **SWARM** | Where the track's sound comes from. The last seven are MAGPIE's own: three that cut samples up, and four instruments |
| Core | GRAINS, RESONATOR, DRIVE, ECHO | Granular, resonant filter bank, distortion, delay + reverb |
| Inserts | 23 effects in 7 groups, and any `.efx` files on the card | Filter, EQ, Modulation, Dynamics, Dirt, Delay, Reverb |

## Track types

The source decides what a track is:

| Source | Track type | Played from |
| --- | --- | --- |
| STREAM | Sample playback from disk, synced or stretched | PLAY, pads (slices), MIDI |
| LOOPER | A loop up to 6 minutes: record, overdub, varispeed | SAMPLE RECORD, PLAY |
| SAMPLER | 8-voice sampler | pads, STEPS, MIDI |
| STRETCH | Time-stretch and pitch-shift for loops, synced or free | PLAY, pads (slices), MIDI |
| **SLICER** | A sample cut at its hits | pads (pieces), STEPS, MIDI |
| **SHUFFLE** | A loop that rearranges itself, in time | PLAY, pads (pieces), STEPS, MIDI |
| **MOSAIC** | Pieces sorted by sound | pads, STEPS, MIDI |
| **STRIKE** | 8-voice drum synth | pads (voices), STEPS, MIDI |
| **LATTICE** | 8-voice multi-model synth with microtonal tuning | pads (tuning degrees), STEPS, MIDI |
| **WAVETABLE** | 8-voice synth, two animated wavetable oscillators | pads (tuning degrees), STEPS, MIDI |
| **SWARM** | Detuned wavetable stack with noise and phase modulation | pads (tuning degrees), STEPS, MIDI |

See [Instruments](08-instruments.md) for these seven and APX.

## Modulation

Each track has five modulators. △ □ ⬡ ○ are WAVE, RANDOM, FOLLOW, ADSR or SEQ, and the fifth, LEAN, is how hard or how long a pad is pressed. Each has eight targets, which can be any setting of anything in the chain, or the track's level, pan, filter and sends.

## A tape beside the engine

What a track just played can be pressed onto its **tape**, a loop that runs beside the engine and before the effects. That frees the engine for another layer, or another sound altogether. The engine's output is always being kept, with the beat each moment fell on, so a press can come late and still be in time.

## Scenes

128 scenes per project, as on the S-4. On the MPC that's PAD BANK A–H × 16 pads, which turns out to be exactly 128. [Navigation](04-navigation.md#scenes--seq) has the details. A scene stores each lane whole: its engine, a second engine if it has one, the effects in order, their bypass and every setting. So a scene change can turn a track into something else.

That has to happen between two audio periods, and making an effect takes longer than one. So each track keeps a spare of every device its other scenes use, made ahead of time, and changing scene only moves pointers and copies settings. A device both scenes use stays put and keeps ringing. An echo or reverb only the old scene used is fed silence until it has died away, so its tail carries over.

## Voice and DSP budget

The MPC Sample has 32 stereo voices and, from Akai's spec, four effect engines in its stock firmware. MAGPIE asks for a lot more than that, so it treats DSP as a **budget**:

1. Every device has an estimated **cost**, as a percentage of the DSP. A bypassed device costs nothing. The costs are listed in [Devices](07-devices.md).
2. The **status bar** shows the project's total. The device list shows each choice's cost and greys out anything that won't fit.
3. The **default project** uses about 4%: one STRIKE, with every effect bypassed and three tracks empty. The whole budget is there to spend.

The cost numbers are estimates until they've been measured. **MEASURE DSP** in the MENU does that on the unit and writes the real ones to the card. Battery operation makes this a real constraint: a project that drains the battery in an hour is a bug.

## The screen and the sound share one lock

The audio thread runs every 2.9 ms and can't be late. The screen, the card and the panel are on another thread, and anything they change is changed under a lock that's held for as short a time as possible: samples are read, projects written and devices built without it, and only the hand-over takes it. If the audio thread finds it held, it waits up to 0.9 ms, which is far longer than any of those need, before it gives up on that period.
