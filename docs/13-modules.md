# 13 · Your own synths and effects

A synth or an effect in MAGPIE can be a text file. Drop `something.syn` or `something.efx` into **MAGPIE/modules** on the SD card, and it's in the list with the built-in ones. No compiler, no toolchain, nothing to install.

If you've never written code, start with the tutorials instead: [write a synth](14-tutorial-synth.md) and [write an effect](15-tutorial-effect.md). They go one line at a time. This page is the reference to come back to.

Two of these files are built into MAGPIE, so you can play them and then read how they work: **[PHASE BEND](17-phase-bend.md)**, a synth, and **[DUCK ECHO](18-duck-echo.md)**, an effect.

## Why text files

A plug-in for hardware like this is normally a compiled program. That means a toolchain on your computer, a build for the right processor, and a crash that takes the whole instrument down when something's wrong. This is something you can write on a phone.

So MAGPIE reads the text and turns it into a short list of audio operations. Nothing in a file can loop forever, reach the card or touch memory it shouldn't, because the language has no way to say it. The worst a file can do is sound bad.

## Where they go

| | |
| --- | --- |
| Synths | `MAGPIE/modules/name.syn`: in the engine list (**B3** on SOUND) |
| Effects | `MAGPIE/modules/name.efx`: in the effects list (**push** on a slot in EFFECTS) |
| File names | 11 letters at most before the dot |
| After adding one while MAGPIE runs | MENU → **READ MODULES AGAIN** |

You can try one without a unit: the [playable MAGPIE](https://thoughtgrain.github.io/magpie/play/) has a **Write your own** box under the panel. It's the same code that runs on the hardware.

A file with a mistake stays in the list with its line number. Push it and the screen says what's wrong, like `LINE 11: I DON'T KNOW PICH · DID YOU MEAN PITCH?`

A project keeps its own copy of every file it uses, so changing or deleting one later doesn't break an old song.

## A whole synth

```syn
name   SMALL ORGAN
about  Two sine waves an octave apart
voices 6
knob   TOP 0 to 100 start 40
low    = sine(note)
high   = sine(note * 2) * top / 100
out    = (low + high) * 0.5
```

And a whole effect:

```efx
name   DARKER
about  A filter with one knob
knob   TONE 100 to 8000 start 1500 hz
out    = lowpass(in, tone)
```

Each line is one of these:

| Line | What it does |
| --- | --- |
| `name MY SYNTH` | What the list calls it, up to 12 letters |
| `about ...` | One line shown under its picture |
| `by ...` | Who made it |
| `voices 6` | How many notes at once, 1 to 8 (synths; 6 if you leave it out) |
| `knob TONE 100 to 8000 start 1200 hz` | A knob: lowest, highest, where it starts, and its unit |
| `choice SHAPE SOFT, HARD, WILD start HARD` | A knob that picks from a list. Its value is 0, 1, 2... Names can be 6 letters. Leave out `start` and it begins on the first |
| `sample BODY` | A place for a sound from the card, with a name of its own. As many as you like ([how](#samples)) |
| `anything = a sum` | Works something out and gives it a name |
| `# a note to yourself` | Ignored |

Capitals don't matter. A knob's name is up to 8 letters, and one with a space in it, like `LOW CUT`, is written `low_cut` in sums. Units are `hz`, `ms`, `seconds`, `semitones`, `db`, `whole` (whole numbers only) and `%`. There's room for 18 knobs.

## What comes out

`out` is the sound. For stereo, write `left` and `right` instead.

## What you're given

| Name | In | What it is |
| --- | --- | --- |
| `note` | synths | How fast the note vibrates, in hertz. It already follows TUNING, ROOT and the pitch wheel |
| `hit` | synths | How hard the pad was hit, 0 to 1 |
| `press` | synths | How hard it's being leaned on now, 0 to 1 |
| `held` | synths | 1 while the pad is down, 0 after |
| `age` | synths | Seconds since the note began |
| `in` | effects | The sound coming in |
| `left`, `right` | effects | The same, one side at a time |
| `time` | both | Seconds, always going up |
| `tempo`, `beat` | both | Beats a minute, and how many seconds one beat lasts |
| `pi` | both | 3.14159... |

## What you can use

Sound goes from −1 to 1, and percentages from 0 to 100.

| Making sound | |
| --- | --- |
| `sine(hz)`, `triangle(hz)` | Soft, plain waves |
| `saw(hz)` | Bright and buzzy. The best thing to put through a filter |
| `square(hz, width)` | Hollow, like an old game. Width is 50 if you leave it out |
| `ramp(hz)` | Not a sound: how far through a wave you are, from 0 up to 1 and round again. For making waves of your own ([PHASE BEND](17-phase-bend.md) is built on it) |
| `noise()` | Hiss |
| `random()` | One number from 0 to 1, new for each note |

| Playing samples | |
| --- | --- |
| `play(body, note)` | Plays a sample at the pitch of the note. `play(body, natural)` is the speed it was recorded at, on every key |
| `play(body, note, start, loop)` | `start` is where it begins, 0 to 100. `loop` is 0 for once, 1 for round and round |
| `play_left(...)`, `play_right(...)` | The same for one side of a stereo file. `play` is both sides together |
| `read(body, place)` | The sample at one spot, 0 to 1. Move `place` however you like: backwards, back and forth, or with a `ramp` |
| `length(body)` | How long it is, in seconds |

| Shaping it | |
| --- | --- |
| `envelope(attack, decay, sustain, release)` | A note's loudness over its life: ms, ms, 0–100, ms (synths) |
| `lowpass(sound, hz, resonance)` | Takes away what's above. `highpass` takes what's below, `bandpass` keeps the middle. Resonance is 0–100 and optional |
| `delay(sound, seconds, repeats)` | An echo, on its own without the original. Repeats is 0–99. Up to 2 seconds in an effect, a quarter of a second in a synth |
| `reverb(sound, seconds)` | A room, on its own (effects) |
| `soft(x)`, `hard(x)`, `fold(x)` | Three kinds of distortion |
| `crush(x, bits)` | Rough, like an old sampler. 16 is clean, 3 isn't |
| `glitch(x, amount)` | The glitches from MAGPIE's own APX: rare from 50, busy near 100 (the part below 50 is about keys, so it does nothing here) |
| `mix(a, b, amount)` | All `a` at 0, all `b` at 100 |

| Numbers | |
| --- | --- |
| `+ - * / ^ ( )` | As on paper; `^` is "to the power of" |
| `semitones(x)`, `decibels(x)` | Turn musical steps or dB into something to multiply by: `note * semitones(7)` is a fifth up |
| `smooth(x, ms)` | Slides instead of jumping |
| `hold(x, hz)` | Looks at `x` that many times a second and keeps what it saw |
| `min max limit abs sqrt floor round sin` | The usual ones. `limit(x, lowest, highest)` |
| `if(question, yes, no)` | `if(press > 0.5, 2, 1)`. Questions use `< > <= >= == !=`, `and`, `or`, `not` |
| `pick(choice, a, b, c)` | For a `choice` line: `pick(shape, saw(note), square(note))` |

## What MAGPIE adds

You don't write these, they're there:

- **TUNING, ROOT and LEVEL** on every synth, **MIX** on every effect.
- **ENVELOPE** on every synth: ADSR, ASR, SWELL, LOOP, PLUCK, DRUM, BELL or 1 SHOT, on a page of its own like the built-in engines. If your file calls `envelope()`, it changes what kind that is. If it doesn't, you get ATTACK, DECAY, SUSTAIN and RELEASE too, so the shortest possible synth, `out = saw(note)`, is already playable. ([What each kind does](04-navigation.md#envelope).) If you call your own knobs ATTACK, DECAY, SUSTAIN or RELEASE they move onto that page.
- **EQ** on every synth, on the page before it: the same six settings as the built-in engines.
- Being a **second sound**, a different one in every scene, locks in STEPS, modulators, LEAN, presets and undo. As far as the rest of MAGPIE knows, it's an engine like any other.

If you use one of those names for a knob of your own, yours is used and MAGPIE doesn't add its own.

## Feedback

A name used **above** the line that gives it a value means what it was one sample ago. That's all feedback is, and it's enough to build a filter by hand:

```efx
name   BY HAND
about  A lowpass filter made of one line
knob   AMOUNT 0 to 100 start 90
before = held_back
held_back = before + (in - before) * (1 - amount / 101)
out    = held_back
```

It costs about twice the DSP, because those files have to run one sample at a time.

## Samples

A `sample` line gives a file a place for a sound from the card. There's no fixed number: two, five or twenty all work, and what limits them is the unit's memory, the same as for the built-in engines.

This one has three. It takes the start of one sound, hands over to the body of another, and has a third behind them:

```syn
# Three samples on one pad: the start of one, the body of another, and air behind them.
# SAMPLE SELECT picks each one, and B2 there says which it's for.
name   LAYERS
about  One sound's start, another's body
voices 6

sample TIP
sample BODY
sample AIR

knob   SWAP   5 to 500    start 60   ms
knob   FROM   0 to 90     start 10   %
knob   FORCE  0 to 100    start 60   %
knob   BREATH 0 to 100    start 20   %
knob   TONE   200 to 12000 start 9000 hz
choice LOOP   OFF, ON

# The start hands over to the body after SWAP
over   = limit(age * 1000 / swap, 0, 1)
start  = play(tip, note) * (1 - over) * mix(100, hit * 100, force) / 100
rest   = play(body, note, from, loop) * over

# The air plays at its own speed on every key, and leaning brings it up
behind = play(air, natural, 0, 1) * limit(breath / 100 + press, 0, 1) * 0.5

out    = lowpass(start + rest + behind, tone)
```

It's on the card as **LAYERS**. What makes it work is `over`, which goes from 0 to 1 in the first 60 ms: one sample is multiplied by `1 - over` and the other by `over`, so the first leaves as the second arrives. That's a crossfade. Ears decide what an instrument is mostly from its first moment, so a thumb piano's start on a bowed string's body sounds like one strange instrument, not two.

[Listen: a thumb piano's start, a bowed body and some room, then leaning in](audio/own-layers.mp3)

**Choosing the sounds.** Load the synth, then press **SAMPLE SELECT**. **B2** says which place the file is for, by the name you gave it: `TO: TIP`, `TO: BODY`, `TO: AIR`, then the tape as usual. After each one it says which place is still empty.

![Picking a file, with TO: TIP on the second button](img/own-layers-pick.png)

The screen then says what's in each.

![LAYERS, with the line TIP THUMB, BODY BOWED, AIR ROOM TONE under its picture](img/own-layers-sound.png)

- **Until you choose**, each place has MAGPIE's starting sound in it, so a new file is never silent.
- **Pitch:** pad 1 with ROOT on C plays a sample as it was recorded, so a sample of a C is in tune from the start.
- **Scenes** can each have different samples in the same places.
- **A project** keeps track of all of them, and copies in any that were recorded on the unit.
- **Changing the file** and reading it again keeps the samples whose names haven't changed.
- **Effects can have them too**, for things like the crackle of a record: `out = in + play(dust, natural, 0, 1) * 0.2`.
- **In the browser** there's no card to choose from, so every place plays the starting sound.

More ideas for a second sample: `mix(play(a, note), play(b, note), blend)` to fade between two, `play(a, note) * play(b, note)` for a ring of the two, or `if(hit > 0.7, play(hard, note), play(soft, note))` to switch on how hard you hit.

## A preset as a file

A `.syn` that begins with `from` is a sound made out of a built-in engine. It sits in the engine list under its own name:

```syn
from LATTICE
name MY KALIMBA
set MODEL PLUCK
set COLOR 22
set DECAY 900
set APX 0
second GLITCH
```

`set` is any setting by its name on the screen, `touch` is TOUCH's page, and `second` picks a 2ND sound. SHIFT + B3, SAVE THIS SOUND writes the same kind of file into `MAGPIE/presets`.

## Limits

| | |
| --- | --- |
| Knobs of your own | 18 |
| Operations | 240, about 60 to 100 lines |
| Samples | No fixed number: as many as fit in memory |
| `delay` | 8 |
| `glitch`, `reverb` | 2 of each |
| Cost | Worked out from the file and shown in the list, like every other device. Fewer `voices` is the quickest way to bring it down |

The code that reads these files is in [`firmware/src/modules`](../firmware/src/modules): `compile.cpp` turns text into operations, and `run.cpp` plays them.
