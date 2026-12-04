# 03 · Architecture

Four parallel stereo tracks, each with five stages in a fixed order, summed through a mixer. That's the shape of the S-4, with plain names for each stage. What CHISEL adds is two instruments in the source slot.

```mermaid
flowchart LR
  subgraph T1["Track △1"]
    direction LR
    M["SOURCE<br/>STREAM · LOOPER · SAMPLER<br/>STRIKE · LATTICE"] --> G["GRAINS"] --> F["RESONATOR"] --> C["DRIVE"] --> S["ECHO"]
  end
  T2["Track □2 · same stages"]
  T3["Track ⬡3 · same stages"]
  T4["Track ○4 · same stages"]
  T1 --> X["MIX<br/>level · DJ filter · pan"]
  T2 --> X
  T3 --> X
  T4 --> X
  X --> O["MAIN<br/>compress · level"]
```

## Stages

| Slot | Devices | Notes |
| --- | --- | --- |
| SOURCE | STREAM, LOOPER, SAMPLER, **STRIKE**, **LATTICE** | Where the track's sound comes from. STRIKE and LATTICE are CHISEL's instruments |
| GRAINS | GRAINS | Granular processing over a 4 s buffer |
| RESONATOR | RESONATOR | 48-band resonant filter bank |
| DRIVE | DRIVE | Distortion, compression, crush and noise |
| ECHO | ECHO | Delay and reverb, with freeze |

Each slot can be bypassed. Switching a slot to a different device keeps the old device's settings, as on the S-4, so you can flip between LOOPER and STRIKE and come back to where you were.

## Track types

The source decides what a track is:

| Source | Track type | Played from |
| --- | --- | --- |
| STREAM | Sample playback from disk, synced or stretched | PLAY, Keys (CHOP slices), MIDI |
| LOOPER | 30-second loop: record, overdub, varispeed | SAMPLE RECORD, PLAY |
| SAMPLER | 8-voice sampler | Keys, MIDI |
| **STRIKE** | 8-voice drum synth | Keys (voices), Step, MIDI |
| **LATTICE** | 8-voice multi-model synth with microtonal tuning | Keys (tuning degrees), Step, MIDI |

See [STRIKE and LATTICE](08-strike-and-lattice.md) for the two new types.

## Modulation

Same as the S-4: four modulators in each of four groups (TRACK, PERFORM, SCENE, MIX). Each one is identified by an action shape: △ □ ⬡ ○. The types are WAVE, RANDOM, FOLLOW and ADSR, and the defaults are RANDOM, RANDOM, WAVE, WAVE.

The one addition is **pad pressure**. Perform macros, the action pads, and per-voice aftertouch in Keys all route pressure to whatever they're mapped to.

## Scenes

128 scenes per project, as on the S-4. On the MPC that's PAD BANK A–H × 16 pads, which turns out to be exactly 128. Launch, quantize, chain, chance, rule and lock work as on the S-4; [Navigation](04-navigation.md) has the details.

## Voice and CPU budget

The MPC Sample has 32 stereo voices. Four tracks × 8 voices uses all 32 in the worst case, before GRAINS and STRIKE's eight drum voices are counted.

1. A **shared voice pool** with per-track caps, set in Project → CONFIG.
2. A **CPU and output meter** in the status bar on every screen.
3. **Cost tiers** for LATTICE models. PLUCK and FM are cheap; KEYS (a modal piano) is the most expensive, so it may cap at 4 voices. I'll set the numbers after profiling on hardware.

Battery operation makes this a design constraint. A project that drains the battery in an hour is a bug.
