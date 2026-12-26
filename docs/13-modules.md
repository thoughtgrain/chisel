# 13 · Your own synths, effects and drums

A synth, an effect or a single drum in MAGPIE can be a text file. Drop `something.syn`, `something.efx` or `something.drm` into **MAGPIE/modules** on the SD card, and it's in the list with the built-in ones. No compiler, no toolchain, nothing to install.

If you've never written code, start with the tutorials instead: [write a synth](14-tutorial-synth.md), [write a drum](21-tutorial-drum.md) and [write an effect](15-tutorial-effect.md). They go one line at a time. This page is the reference to come back to.

Seven of these files are built into MAGPIE, so you can play them and then read how they work: the synths **[PHASE BEND](17-phase-bend.md)**, **TONEWHEEL**, an organ, and **UPRIGHT**, a double bass, the effects **[DUCK ECHO](18-duck-echo.md)** and **ROTARY**, a spinning speaker, and two drums, **[SHAKER and SWISH](#one-drum)**. The organ, the bass, the speaker and the drums are all in [JAZZ BLUES](20-blue-magpie.md).

## Why text files

A plug-in for hardware like this is normally a compiled program. That means a toolchain on your computer, a build for the right processor, and a crash that takes the whole instrument down when something's wrong. This is something you can write on a phone.

So MAGPIE reads the text and turns it into a short list of audio operations. Nothing in a file can loop forever, reach the card or touch memory it shouldn't, because the language has no way to say it. The worst a file can do is sound bad.

## Where they go

| | |
| --- | --- |
| Synths | `MAGPIE/modules/name.syn`: in the list of sounds. On SOUND, press **B3**, the right button above the screen |
| Effects | `MAGPIE/modules/name.efx`: in the list of effects. On EFFECTS, press **B3** on + ADD, or push the ENCODER |
| Drums | `MAGPIE/modules/name.drm`: in the same list as synths, when you're on a **STRIKE** track |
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
| `picture ...` | What to draw on its screen. Leave it out and you get the sound, live ([how](#its-picture)) |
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
| `keys` | synths | How many pads are down, 1 or more. It glides, so you can turn each note down a little as you add more |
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
| `wheel(hz)` | A sine that was already turning before the note began, so two notes that need the same one are exactly in step. It's what keeps TONEWHEEL's chords smooth. It's for organs, and for a vibrato every note shares |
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

## Its screen

You don't lay anything out. The knobs appear in the order you write them, six to a page: the first three are on the knobs under the screen, left to right, the next three are the same knobs with SHIFT held, and the seventh starts page 2. So the order of the lines is the layout, and the three you'll reach for most go first.

## Its picture

This part is optional. With no `picture` line, the screen shows the sound as it plays, and that's fine for most files.

**One line is enough to change it.** `picture` and a name draws that value as it goes by:

```efx
knob   AMOUNT 0 to 100 start 60 %
loud   = smooth(abs(in), 20)
out    = in * (1 - loud * amount / 100)
picture loud over 2 seconds
```

**For more, say what kind of drawing it is.** Up to 8 lines, and they're drawn on top of each other in the order you write them.

| Line | What it draws |
| --- | --- |
| `picture quiet` | A value as it goes by, over the last 40 ms. The same as `picture trace quiet` |
| `picture quiet over 3 seconds` | The same, slower. From 3 ms to 30 seconds. `ms` works too |
| `picture line sin(x * 6.28)` | A curve. `x` goes from 0 to 1 across the screen |
| `picture line shape across ms 0 to 2000` | A curve of something in your file, as something else in it goes from one number to another. Leave the numbers out for 0 to 1 |
| `picture stack wave across a through ms 0 to 900` | The same curve nine times, one behind another, as a second thing changes. The front one is where `ms` is 0 and the back is 900. The lit one is where it is now |
| `picture dot place, level` | A marker: how far across, then how far up |
| `picture bar press` | An upright meter at the right, from 0 to 1 |
| `picture sample body` | The shape of a sample |

And three things that go with any of them:

| | |
| --- | --- |
| `left`, `right` | Only that half of the screen: `picture left line ...` |
| `dim` | Greyed, for what's only there to compare with: `picture dim line x` |
| `height -2 to 2` | At the end: the lowest and highest it can show. Without it, dots and bars go from 0 to 1 and the rest from −1 to 1 |

**`across` is the useful one.** Say your file has `ms = age * 1000`, and a few lines later a `shape` worked out from it. `picture line shape across ms 0 to 2000` runs `ms` from 0 to 2000, works out everything that depends on it again, and draws what `shape` comes to. You don't write any of the sums twice, so the picture can't disagree with the sound. **`stack` does that with two things at once**, and it's how PHASE BEND draws a whole note, from its bright start at the front to where it settles at the back:

![PHASE BEND on PULSE: a narrow spike at the front that widens into a low hill at the back](img/own-phase-pulse.png)

What to know:

- **It moves with the knobs**, modulators and locks. With nothing playing, a synth is drawn as if pad 1 had just been hit.
- **With several notes held**, it follows the newest.
- **It can't change the sound.** Curves, dots and bars are worked out only when the screen is drawn.
- **`across` can't go through anything with a memory**, like a filter, an echo or `smooth`: what those do depends on what came before. If you try, the screen says which line it is.
- **`x` is only a word here.** If your file already has something called `x`, yours is used.
- The line under the picture is still `about`, or the samples' names once you've picked some.
- The ENVELOPE and EQ pages have their own pictures, and those stay as they are.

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

# On the screen: the start, the body, and how much air there is
picture left sample tip
picture right sample body
picture bar limit(breath / 100 + press, 0, 1)

out    = lowpass(start + rest + behind, tone)
```

It's on the card as **LAYERS**. What makes it work is `over`, which goes from 0 to 1 in the first 60 ms: one sample is multiplied by `1 - over` and the other by `over`, so the first leaves as the second arrives. That's a crossfade. Ears decide what an instrument is mostly from its first moment, so a thumb piano's start on a bowed string's body sounds like one strange instrument, not two.

[Listen: a thumb piano's start, a bowed body and some room, then leaning in](audio/own-layers.mp3)

**Choosing the sounds.** Load the synth, then press **SAMPLE SELECT**, on the right side just above the ENCODER. **B2**, the middle button above the screen, says which place the file is for, by the name you gave it: `TO: TIP`, `TO: BODY`, `TO: AIR`, then the tape as usual. After each one it says which place is still empty.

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

### A synth that brings its own sample

Say where a sample is, and the file has it from the start, with nothing to choose:

```
sample BODY from KEYS/PIANO.wav
```

It starts from `MAGPIE/samples`, so this is `MAGPIE/samples/KEYS/PIANO.wav`. You can still swap it with SAMPLE SELECT. To give a synth to someone else, give them both files.

[SOUND TO FILE](04-navigation.md#sound-to-file) writes files like this. Open one: it's eleven notes end to end in one recording, and three lines work out which to play. `hold(..., 0)` is the useful trick in there. At 0 Hz it takes its value once, when the note begins, and keeps it.

More ideas for a second sample: `mix(play(a, note), play(b, note), blend)` to fade between two, `play(a, note) * play(b, note)` for a ring of the two, or `if(hit > 0.7, play(hard, note), play(soft, note))` to switch on how hard you hit.

## One drum

New to this? [The drum tutorial](21-tutorial-drum.md) builds one a line at a time.

A `.drm` is **one of STRIKE's eight drums**, and not a whole kit. That's on purpose: STRIKE already has the levels, the accents, the steps for each drum and the envelope, so a file only has to make one hit. It also means you can swap one drum in a kit you like and leave the other seven alone.

**To use one:** on a STRIKE track, hit the drum you want to replace, then press **B3**, the right button above the screen. The files are in the list, marked **ONE DRUM**. Push, and MODEL has the file's name on that drum. MODEL turns it back into one of STRIKE's own.

```drm
name   TOCK
about  A wooden block

set    DECAY 90
set    TONE  40

ring   = 0.001 ^ (age / decay)
wood   = sine(900 * tune) + sine(1480 * tune) * tone / 100
knock  = noise() * 0.001 ^ (age / 0.004) * snap / 100
out    = (wood * ring + knock) * 0.4
```

There are no knobs to write, because the drum has STRIKE's. You read them by name:

| Name | What it is |
| --- | --- |
| `tune` | TUNE, as something to multiply by: 1 is as written, 2 an octave up |
| `decay` | How long DECAY is set to, in seconds, the same as `age` |
| `tone`, `snap` | TONE and SNAP, 0 to 100 |
| `hit`, `press`, `held`, `age` | The same as in a synth |

**`set` says where the knobs start** when the drum is picked: `set DECAY 90`. TUNE, DECAY, TONE and SNAP can be set.

**Make it a little different every time.** Two hits exactly alike, one after the other, are what makes a drum machine sound like one. `random()` gives a new number for each hit, and SHAKER uses it in three places: how long the shake takes, how long it rings and how bright the tin is.

A drum's file can't use `delay`, `reverb`, `glitch`, samples, a picture, or `left` and `right`, and it can be about a third as long as a synth's. All eight can sound at once, on top of everything else the unit is doing, and effects are one press away on the track. A kit you save keeps its file drums, and so does a project.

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

The code that reads these files is in [`firmware/src/modules`](../firmware/src/modules): `compile.cpp` turns text into operations, and `run.cpp` plays them.
