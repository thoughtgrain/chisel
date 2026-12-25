# 18 · How DUCK ECHO is built

DUCK ECHO is an echo that gets out of the way. While you play, it steps back. When you stop, it comes up and fills the gap. It's in MAGPIE's list of effects, and like [PHASE BEND](17-phase-bend.md) it's a text file, so this page shows how it works.

If effects in a file are new to you, [the effect tutorial](15-tutorial-effect.md) comes first.

[Listen: an ordinary echo, with DUCK at 0](audio/own-duck-off.mp3)

[Listen: the same notes, with DUCK at 90](audio/own-duck-on.mp3)

## The problem it solves

An echo is lovely in a gap and a mess everywhere else. The repeats of the last note land on top of the next one, and both get harder to hear. The usual answer is to turn the echo down, but then it's too quiet in the gaps, where you wanted it.

Mixing engineers fix it by hand, pushing the echo up at the end of each line. This does the same thing by listening.

## Step 1: an echo in time

```efx
choice EVERY 1/16, 1/8, 1/8D, 1/4, 1/4D  start 1/8D

wait = min(beat * pick(every, 0.25, 0.5, 0.75, 1, 1.5), 1.9)
echo = delay(in, wait)
out  = in + echo
```

`beat` is how many seconds a beat lasts, so the echo follows the tempo. A quarter of a beat is a 1/16, and 0.75 is a dotted eighth, the one that lands between the beats. `min(..., 1.9)` is there because a `delay` can hold 2 seconds, and a slow tempo could ask for more.

## Step 2: repeats that wear out

```efx
echo  = delay(in + again, wait)
again = highpass(lowpass(echo, tone), thin) * repeats / 100
```

`again` is used on the line *above* the one that gives it a value. In these files that means "what it was a moment ago", and it's how you make **feedback**: the echo goes back into the delay, so it echoes too.

It goes through two filters on the way. Each repeat loses a little top and a little bottom, so the fifth is darker and thinner than the first. Tape echoes did that because they weren't very good, and it turned out to be the best thing about them: old repeats sink into the background by themselves.

## Step 3: notice how loud you are

```efx
forget = 0.001 ^ (1 / (return * 44.1))
loud   = max(abs(in), loud * forget)
```

This is called an **envelope follower**, and it's two ideas in one line.

- `abs(in)` is how far the sound is from silence right now, whichever way it's going.
- `loud * forget` is what it was a moment ago, a tiny bit smaller.

`max` takes the bigger one. When a note arrives, `loud` jumps up at once. When it ends, `loud` drifts down slowly. It notices at once and forgets slowly, and that's the behaviour we're after.

`forget` turns RETURN into the right "tiny bit". There are 44.1 samples in a millisecond, and `0.001` is as good as silent, so this is the number that gets you from full to nothing in RETURN milliseconds.

## Step 4: step back

```efx
quiet = 1 - min(loud * 4, 1) * duck / 100
out   = in + echo * smooth(quiet, 8)
```

The louder you are, the smaller `quiet` is. `loud * 4` means a normal playing level already counts as loud, so it doesn't take a hard hit to work, and `min(..., 1)` stops it there.

`smooth(..., 8)` spreads each change over 8 milliseconds. Without it the echo would switch down in an instant, and you'd hear a click at the start of every note.

Only the *echo* is multiplied by `quiet`. The delay itself keeps running at full level, so when the echo comes up, everything you played is still in there. Turning down what goes *into* the delay would lose it.

## Step 5: show it working

```efx
picture dim min(loud * 4, 1) over 3 seconds  height 0 to 1
picture quiet over 3 seconds  height 0 to 1
```

Two lines, both optional. The dim one is how loud you are, and the bright one is how far up the echo is, over the last three seconds. You play, one rises and the other drops, and in the gap they change places. It's also the quickest way to set RETURN: turn it until the bright line gets back up just before your next phrase.

![DUCK ECHO while playing: a dim line jumping up at each note, and a bright one dropping at the same moment and climbing back](img/own-duck-picture.png)

## The whole file

```efx
# An echo that gets out of the way while you play, and comes up in the gaps.
# How it's built: docs, chapter 18.
name   DUCK ECHO
about  An echo that waits until you stop

choice EVERY   1/16, 1/8, 1/8D, 1/4, 1/4D  start 1/8D
knob   REPEATS 0 to 95     start 55   %
knob   DUCK    0 to 100    start 70   %
knob   RETURN  40 to 1500  start 300  ms
knob   TONE    300 to 9000 start 3000 hz
knob   THIN    20 to 1000  start 150  hz

# Each repeat goes back in, a little darker and a little thinner
wait    = min(beat * pick(every, 0.25, 0.5, 0.75, 1, 1.5), 1.9)
echo    = delay(in + again, wait)
again   = highpass(lowpass(echo, tone), thin) * repeats / 100

# Notice a sound at once, forget it slowly
forget = 0.001 ^ (1 / (return * 44.1))
loud   = max(abs(in), loud * forget)
quiet  = 1 - min(loud * 4, 1) * duck / 100

# On the screen: how loud you are, dim, and how far up the echo is
picture dim min(loud * 4, 1) over 3 seconds  height 0 to 1
picture quiet over 3 seconds  height 0 to 1

out    = in + echo * smooth(quiet, 8)
```

MIX is added by MAGPIE. Halfway or less is usually plenty.

## Where to use it

Add it from the end of the chain in EFFECTS: turn past the last effect to **+ ADD** and push. There are eight presets.

| Preset | For |
| --- | --- |
| ROOM TO PLAY | A place to start, on anything |
| DOTTED GAPS | Keys and plucks, with the 1/8D bounce |
| QUARTER WAIT | Slow parts that need room |
| VOCAL THROW | Voices and leads. It hides nearly completely while they sing |
| SLAP BEHIND | A short one, for thickness |
| DUB SPACE | Dark, long, and full of repeats |
| BUSY DRUMS | A beat with a lot in it. Only the holes get filled |
| LONG TAIL | The end of a section. It can go on for a very long time |

## Make it yours

The file is on the card as `MAGPIE/modules/duckecho.efx`. Change it there and MAGPIE uses yours.

- **Turn it inside out.** `quiet = min(loud * 4, 1)` gives you an echo you only hear *while* you play.
- **Duck a room.** Swap the `delay` line for `echo = reverb(in, 3)` and take out `again`.
- **Something in the gaps.** Add `sample ROOM`, and `play(room, natural, 0, 1) * quiet * 0.1` to `out`. Now the silence between your notes has a place in it.
