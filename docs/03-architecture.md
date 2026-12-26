# 03 · Architecture

This is how MAGPIE fits together: what a track is made of, how the sound gets out, and what happens when you change scene. It helps to know, but you don't need it to play.

## A track

There are four tracks. In each one, sound starts at an **engine** and goes through up to four **effects**, left to right. Then the four are mixed together.

```mermaid
flowchart LR
  subgraph T1["Track △1"]
    direction LR
    M["ENGINE<br/>STREAM · LOOPER · SAMPLER · STRETCH<br/>SLICER · SHUFFLE · MOSAIC · CRUMBS<br/>STRIKE · LATTICE<br/>WAVETABLE · SWARM"] --> E["up to 4 effects<br/>in any order"] -.-> P["the PAD FX pads' own,<br/>while one is held"]
  end
  T2["Track □2"]
  T3["Track ⬡3"]
  T4["Track ○4"]
  T1 --> X["MIX<br/>level · filter · pan"]
  T2 --> X
  T3 --> X
  T4 --> X
  X --> O["MAIN<br/>OTT · EQ · compressor<br/>level · limiter"]
```

A few rules keep it simple:

- **The engine is always first.** Everything after it changes its sound.
- **A track starts with no effects.** I tried four that were always there but switched off, and they were four things to walk past.
- **Four effects at most.** That's enough to shape a track, few enough to see at once, and four tracks can afford it. A project from before the limit keeps all it had.
- **PAD FX pads bring their own.** They work on any track, and there's nothing to set up or tidy away.
- **Moving an effect keeps its settings**, so you can try another order while the song plays.

### Why it starts nearly empty

A new project has one drum kit on track 1, with a beat, and three empty tracks. An earlier version had a sound, three effects and a pattern on all four. Pressing PLAY was a wall of sound, and the first thing you did was take it apart. Building on one beat is a better start.

If you swap a track's engine, the old one's settings are kept, so you can go back to where you were.

## The engines

An engine is what makes a track's sound.

| Engine | What it is |
| --- | --- |
| **STREAM** | Plays a recording, of any length |
| **LOOPER** | Records and layers a loop, up to 6 minutes |
| **SAMPLER** | Plays a sample from the pads, up to 8 notes at once |
| **STRETCH** | Changes a loop's speed and pitch separately |
| **SLICER** | A sample cut at its hits, one to a pad |
| **SHUFFLE** | A loop that rearranges itself in time |
| **MOSAIC** | The pieces of a sample, sorted by sound |
| **CRUMBS** | The pieces of a sample, frozen into clouds |
| **STRIKE** | A drum synth with eight drums |
| **LATTICE** | A synth with many models and tunings |
| **WAVETABLE** | A synth with two moving waves |
| **SWARM** | A big, detuned stack |

[Instruments](08-instruments.md) has the last eight in detail, and [Devices](07-devices.md) has every setting of everything. You can also [write your own](13-modules.md).

## Modulation

Modulators turn knobs for you. Each track has five. Four are named by shape, △ □ ⬡ ○, and each can be a wave, a random movement, the track's own loudness, an envelope or a row of steps. The fifth, LEAN, is your finger: how hard or how long you press.

Each can move up to eight settings, anywhere on the track. [Here's how](04-navigation.md#modulators).

## Tape

Each track also has a tape, a loop that plays beside the engine and goes through the same effects. Pressing what you just played onto it frees the engine for something else. [More on tape](04-navigation.md#record-and-tape--sample-record).

## Scenes

A project has 128 [scenes](04-navigation.md#scenes--seq-seq), in eight banks of sixteen. Each keeps all four tracks whole: engines, effects, every setting, steps and tape. So changing scene can turn a track into something else.

The change has to happen in under 3 milliseconds, and making a new effect takes longer than that. So each track has a spare of everything its other scenes need, ready ahead of time. Changing scene only swaps them over. An effect both scenes use carries on ringing, and one that only the old scene had fades out by itself.

## Processing power

All of this shares one budget, and MAGPIE shows you how it's going:

- **The top right corner of the screen** says how much is in use, as DSP.
- **The lists grey out** whatever won't fit in what's left.
- **An effect that's switched off costs nothing.**
- **A new project uses very little**, so nearly all of it is yours.

If you're running low, [press a track to tape](04-navigation.md#record-and-tape--sample-record), or turn a big sound into [a file](04-navigation.md#sound-to-file).

## Never late

The audio needs a new block every 2.9 milliseconds, and one late block is a click. So it has a thread of its own. The screen, the card and the panel are on another, and do their slow work first: reading files, building effects, writing projects. Only the last step, handing over the result, makes the audio wait, and never for more than 0.9 milliseconds.
