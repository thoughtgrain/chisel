# 17 · How PHASE BEND is built

PHASE BEND is a synth in MAGPIE's engine list that's also a text file. It makes sound the way Casio's CZ synths did in the 1980s, by reading a plain sine wave at uneven speed. This page takes it apart, so you can change it or borrow from it.

If words like *knob* and `out` are new, [the synth tutorial](14-tutorial-synth.md) comes first.

[Listen: SAW, SQUARE, PULSE and RESO, each starting bright and settling](audio/own-phase-waves.mp3)

## The idea

Most synths start with something bright and take away what they don't want with a filter. This one goes the other way: it starts with a sine, the plainest sound there is, and bends it until it's bright.

Picture a sine wave drawn on paper, and your finger following it from left to right. At a steady speed you hear a sine. Now hurry through the first half and stroll through the second. Your finger follows the same line and still finishes on time, so the note is the same. But what comes out has a steep side and a gentle side, and that's a different sound: close to a saw.

![Four landscapes made of waves, for SAW, SQUARE, PULSE and RESO. In each one the front wave is sharp and the ones behind it soften into a plain curve](img/own-phase-four.png)

This is what it looks like on the unit: SAW and SQUARE on top, PULSE and RESO below. The front ridge is the wave as the note begins, bent as far as it goes. Each one behind it is a little later and a little less bent, until the back is nearly the plain sine it's all made from. The steeper the front, the brighter the start.

That's why it suits a small instrument. There's no filter to work out, and one number, how bent it is, takes you from a flute to a brass section.

## Step 1: know where you are

```syn
place = ramp(note)
out   = 0 - sin(2 * pi * place + pi / 2)
```

`ramp(note)` is the finger. It goes from 0 to 1 once for every wave, as many times a second as the note needs. You can't hear it as it is, because it's a position and not a sound.

`sin` turns the position into the wave. The `2 * pi` is there because `sin` measures a full circle as 6.28, and `+ pi / 2` starts it at the bottom of its curve. That part matters: at the bottom a sine is flat for a moment, so when the reading speed changes there, nothing clicks.

It sounds like a sine, which is right. So far the finger moves evenly.

## Step 2: bend it

```syn
knob BEND 0 to 100 start 75 %

quick  = 0.02 ^ (bend / 100)
corner = quick / 2

place  = ramp(note)
bent   = if(place < corner, place * 0.5 / corner, 0.5 + (place - corner) * 0.5 / (1 - corner))
out    = 0 - sin(2 * pi * bent + pi / 2)
```

`corner` is where the hurrying stops. Before it, the first half of the sine has to fit into a small space, so it's read quickly. After it, the second half gets all the room that's left.

**Why `0.02 ^ (bend / 100)` and not just the knob?** The first version did the obvious thing and used `1 - bend / 100`. It was dull until the last few clicks, and then everything happened at once. Ears hear brightness by *how many times* sharper something is, not by how much. Raising a small number to a power makes every part of the knob do about the same amount of work.

## Step 3: let it settle

A sound that stays bright is a buzz. Most real ones begin bright and mellow as they ring, so that's what SWEEP and STAYS are:

```syn
ms     = age * 1000
moving = if(ms < rise, ms / rise, 0.05 ^ ((ms - rise) / sweep))
amount = mix(stays, 100, moving * 100) / 100
```

`age` is how long the note has been going. `moving` climbs to 1 over RISE, then falls away over SWEEP. `mix` keeps it from falling further than STAYS.

With RISE at 0 it's a pluck or a piano. With RISE at 100 ms it's brass, because a brass player's note takes a moment to open up. One line covers both.

This is the part to play with first. **SWEEP and STAYS do most of the work in the presets**, much as a filter's envelope would on another synth.

## Step 4: put hands on it

```syn
power  = mix(100, hit * 100, force) / 100
bent   = limit(bend / 100 * amount * power + press * lean / 100, 0, 1)
```

FORCE is how much a softer hit is a duller one. At 0, every hit is as bright as the next. LEAN is how far leaning on the pad bends it again, while the note is already sounding. `limit` keeps it all between 0 and 1, however hard you do both.

## Step 5: keep high notes clean

```syn
quick  = limit(hz / 9000, 0.008, 1) ^ bent
```

A digital instrument can't play anything above 22,050 Hz. Ask it to, and the sound folds back down as a harsh tone that has nothing to do with the note. That's called **aliasing**. High notes get there soonest, so this gives them less bend to begin with. A low bass can go all the way.

## Step 6: four ways to move a finger

| WAVE | How it reads the sine | What it's good for |
| --- | --- | --- |
| **SAW** | Quickly through half, slowly through the rest | Basses, brass, strings |
| **SQUARE** | Quick, wait, quick, wait | Hollow leads, organs |
| **PULSE** | The whole wave at once, then wait | Clavs, electric pianos |
| **RESO** | Several times over, fading out across each wave | Ringing sweeps |

RESO is the clever one. `ramp` goes round up to 25 times inside one note, and each time through is quieter than the last. To your ear that's a filter with its resonance turned up, and there's still no filter in it. `lift` moves RESO up so that every wave begins and ends at nothing. Without it there's a jump where two waves meet, and a jump is a click, hundreds of times a second.

`pick(wave, saw_a, sq_a, pul_a, a * rings)` chooses between them.

## Step 7: two of them

One wave on its own is a bit still. So the file does it all twice and adds them up, with the second a few hundredths of a semitone sharp (DETUNE) or a whole interval away (OTHER). The two drift in and out of step, and that's the warmth in the pads. BLEND is how loud the second one is.

`highpass(..., 15)` at the end takes out anything too low to hear. A lopsided wave can sit off-centre, and that wastes loudness.

## Step 8: draw it

The landscape on the screen is one line at the end of the file, and it's optional:

```syn
picture stack one * (1 - lift / 2) across a  through moving 1 to 0  height -1.05 to 1.05
```

It reads like a sentence. Draw `one`, the first wave, **across** `a`, which is one trip along it. Then do it again and again, going **through** `moving` from 1, where the note starts, to 0, where it ends up. Each time is a ridge further back. (`1 - lift / 2` only brings RESO down to the same size as the rest.)

`moving` is the line from step 3 that says how far the note has settled. So the lit ridge is where the note is *now*, and as you hold one it moves back through the landscape.

![A note settling: the lit ridge is near the back](img/own-phase-settling.png)

Turn BEND and the whole landscape sharpens. Turn STAYS up and the back never quite goes flat. SWEEP doesn't change its shape at all, only how fast the light moves through it.

[The reference](13-modules.md#its-picture) has everything else a file can draw.

## The whole file

```syn
# Phase distortion, the way Casio's CZ synths made their sounds in the 1980s:
# take a sine wave, and read it at uneven speed. How it's built: docs, chapter 17.
name   PHASE BEND
about  A sine wave read at uneven speed
voices 6

choice WAVE   SAW, SQUARE, PULSE, RESO
knob   BEND   0 to 100    start 75   %
knob   SWEEP  20 to 6000  start 900  ms
knob   STAYS  0 to 100    start 20   %
knob   FORCE  0 to 100    start 40   %
knob   LEAN   0 to 100    start 50   %
knob   RISE   0 to 3000   start 0    ms
knob   DETUNE 0 to 50     start 6
knob   OTHER  -12 to 12   start 0    semitones
knob   BLEND  0 to 100    start 40   %
knob   OCTAVE -2 to 2     start 0    whole

# How bent it is: up over RISE, down over SWEEP, and never below STAYS
ms     = age * 1000
moving = if(ms < rise, ms / rise, 0.05 ^ ((ms - rise) / sweep))
amount = mix(stays, 100, moving * 100) / 100
power  = mix(100, hit * 100, force) / 100
bent   = limit(bend / 100 * amount * power + press * lean / 100, 0, 1)

# How fast the note goes, with OCTAVE
hz     = note * 2 ^ octave

# How much of the wave the quick part gets. 1 is a plain sine, and tiny is bright.
# High notes stop sooner, so they stay clean.
quick  = limit(hz / 9000, 0.008, 1) ^ bent
corner = quick / 2
rings  = 1 + bent * limit(6000 / hz, 1, 24)

# RESO begins each wave from nothing, so there's no jump where they meet
lift   = if(wave == 3, 1, 0)

# The first wave
a      = ramp(hz)
half_a = floor(a * 2)
saw_a  = if(a < corner, a * 0.5 / corner, 0.5 + (a - corner) * 0.5 / (1 - corner))
sq_a   = (half_a + min((a * 2 - half_a) / quick, 1)) / 2
pul_a  = min(a / quick, 1)
bent_a = pick(wave, saw_a, sq_a, pul_a, a * rings)
one    = (lift - sin(2 * pi * bent_a + pi / 2)) * if(wave == 3, 1 - a, 1)

# The second, a little out of tune or some way off, through the same bend
b      = ramp(hz * semitones(other + detune / 100))
half_b = floor(b * 2)
saw_b  = if(b < corner, b * 0.5 / corner, 0.5 + (b - corner) * 0.5 / (1 - corner))
sq_b   = (half_b + min((b * 2 - half_b) / quick, 1)) / 2
pul_b  = min(b / quick, 1)
bent_b = pick(wave, saw_b, sq_b, pul_b, b * rings)
two    = (lift - sin(2 * pi * bent_b + pi / 2)) * if(wave == 3, 1 - b, 1)

# On the screen: one wave after another, from the start of the note at the front to where it settles
picture stack one * (1 - lift / 2) across a  through moving 1 to 0  height -1.05 to 1.05

out    = highpass(one + two * blend / 100, 15) * 0.5
```

MAGPIE adds the rest by itself: ENVELOPE, EQ, TUNING, ROOT and LEVEL.

## Presets

There are 22, sorted with every other sound, so they turn up under BASSES, PADS and the rest.

![PHASE BEND's presets, with CZ BASS picked](img/own-phase-presets.png)

[Listen: CZ BASS, CZ PIANO, SOFT BRASS, WARM STRINGS and HARP](audio/own-phase-presets.mp3)

| Kind | |
| --- | --- |
| Basses | CZ BASS, ROUND BASS, SQUARE BASS, SLAP BASS, RESO BASS |
| Leads | SOFT BRASS, SYNC LEAD, SQUARE LEAD, FIFTHS, WHISTLE |
| Pads | WARM STRINGS, GLASS PAD, SLOW SWEEP, HOLLOW CHOIR |
| Keys | CZ PIANO, ELECTRIC KEYS, CLAV, ORGAN |
| Plucks and mallets | HARP, SMALL PLUCK, CHIME, WOOD BARS |

## Make it yours

The file is also on the card, in `MAGPIE/modules/phasebend.syn`. If you change that one, MAGPIE uses it in place of its own. Delete it and the original is back. To keep both, save yours under another name.

Three things to try:

- **Bend a sample.** Add `sample BODY`, and use `read(body, bent_a)` where the sine is. Short, single-wave samples work best.
- **A fifth wave.** Write your own line for how the finger moves, from 0 to 1, and add it to `choice` and `pick`.
- **Wobble the bend.** `+ sine(5) * 0.1` inside `bent`.
