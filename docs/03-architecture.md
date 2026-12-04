# 03 · Architecture

Four parallel stereo tracks, each with five device slots in a fixed order, summed through a mixer. That's the S-4's shape exactly. What CHISEL adds is two more choices in the Material slot.

```mermaid
flowchart LR
  subgraph T1["Track △1"]
    direction LR
    M["MATERIAL<br/>DISC · TAPE · POLY<br/>STRIKE · LATTICE"] --> G["GRANULAR<br/>MOSAIC"] --> F["FILTER<br/>RING"] --> C["COLOR<br/>DEFORM"] --> S["SPACE<br/>VAST"]
  end
  T2["Track □2 · same slots"]
  T3["Track ⬡3 · same slots"]
  T4["Track ○4 · same slots"]
  T1 --> X["MIX<br/>level · DJ filter · pan"]
  T2 --> X
  T3 --> X
  T4 --> X
  X --> O["MAIN<br/>compress · level"]
```

## Device slots

| Slot | Devices | Notes |
| --- | --- | --- |
| Material | DISC, TAPE, POLY, **STRIKE**, **LATTICE** | STRIKE and LATTICE are new in CHISEL |
| Granular | MOSAIC | |
| Filter | RING | |
| Color | DEFORM | |
| Space | VAST | |

Each slot can be bypassed. Switching a slot to a different device keeps the old device's settings, as on the S-4, so you can flip between TAPE and STRIKE and come back to where you were.

## Track types

The Material decides what a track is:

| Material | Track type | Played from |
| --- | --- | --- |
| DISC | Sample playback from disk, synced or stretched | PLAY, Keys (CHOP slices), MIDI |
| TAPE | 30-second tape loop: record, overdub, varispeed | SAMPLE RECORD, PLAY |
| POLY | 8-voice sampler | Keys, MIDI |
| **STRIKE** | 8-voice drum synth | Keys (voices), Step, MIDI |
| **LATTICE** | 8-voice multi-model synth with microtonal tuning | Keys (tuning degrees), Step, MIDI |

See [STRIKE and LATTICE](08-strike-and-lattice.md) for the two new types.

## Modulation

Same as the S-4: four modulators in each of four groups (TRACK, PERFORM, SCENE, MIX). Each one is identified by an action shape: △ □ ⬡ ○. The types are WAVE, RANDOM, FOLLOW and ADSR, and the defaults are RANDOM, RANDOM, WAVE, WAVE.

The one addition is **pad pressure**. Perform macros, the action pads, and per-voice aftertouch in Keys all route pressure to whatever they're mapped to.

## Scenes

128 scenes per project, as on the S-4. On the MPC that's PAD BANK A–H × 16 pads, which turns out to be exactly 128. Launch, quantize, chain, chance, rule and lock work as on the S-4; [Navigation](04-navigation.md) has the details.

## Voice and CPU budget

The MPC Sample has 32 stereo voices. Four tracks × 8 voices uses all 32 in the worst case, before Mosaic grains and STRIKE's eight drum voices are counted.

1. A **shared voice pool** with per-track caps, set in Project → CONFIG.
2. A **CPU and output meter** in the status bar on every screen.
3. **Cost tiers** for LATTICE models. PLUCK and FM are cheap; KEYS (a modal piano) is the most expensive, so it may cap at 4 voices. I'll set the numbers after profiling on hardware.

Battery operation makes this a design constraint. A project that drains the battery in an hour is a bug.
