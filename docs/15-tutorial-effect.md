# 15 · Tutorial: write an effect

A synth makes a sound. An effect takes a sound that's already there and does something to it: an echo, a wobble, a phone call from 1950. You're going to make one that does the first two.

You'll meet some ideas that are in every programming language too, and I'll give each its proper name. This doesn't need any coding or maths to start with. If you've done [the synth tutorial](14-tutorial-synth.md) some of it will be familiar, but you can do this one first. It takes about twenty minutes. As before, there's [a way to do it with AI](#the-other-way-with-ai) at the end.

## Setup

1. Open the [playable MAGPIE](https://thoughtgrain.github.io/magpie/play/) in a web browser.
2. Press **Start sound**, at the top right, then the **PLAY** button on the instrument. A beat starts. That's what we'll be changing.
3. Scroll down to **Write your own**.
4. Clear the box, and set the file name to `mine.efx`. (`.efx` is short for effects.)

> **Turn your volume down first.** Effects can get loud by surprise, echoes most of all.

## Step 1: do nothing

```efx
out = in
```

Press **Play it**. Nothing changes, and that's correct. `in` is the sound coming in, `out` is the sound going out, and you've said they're the same.

It's worth starting here, because every effect ever made is this line with something in the middle. It's also a good habit for writing any program: **begin with something tiny that works**, then add one thing at a time. If it breaks, you know what did it.

## Step 2: turn it down

```efx
out = in * 0.5
```

Quieter. **Sound is just numbers**, 44,100 of them every second, each one saying how far to push the speaker. Multiply them all by a half and every push is half as big. Multiplying is a volume control, and once you've got that, most of this page is easy.

Give yourself a knob for it:

```efx
name   MY EFFECT

knob   DEPTH  0 to 100  start 60

out    = in * depth / 100
```

The `knob` line says: call it DEPTH, it goes from 0 to 100, start at 60. After that the word `depth` in a sum means wherever the knob is. A name that stands for a value is called a **variable**. Dividing by 100 turns "60" into "0.6", which is a useful size to multiply by.

Turn K1, the left of the three knobs under the screen, and you'll hear it. (If the number doesn't quite follow your knob at first, keep turning. It moves towards the knob until they meet, so the sound never jumps.)

## Step 3: turn it down, over and over

Now imagine a hand turning that knob down and up, four times every second. That's an effect called **tremolo**. It's on half the guitar records of the 1960s.

We don't need a hand. We need something that goes up and down smoothly by itself:

![A sine wave going between minus 1 and 1, and the same wave moved up and halved so it goes between 0 and 1](img/tut-lift.svg)

```efx
name   MY EFFECT

knob   SPEED  0.1 to 20  start 4  hz
knob   DEPTH  0 to 100   start 60

wave   = (sine(speed) + 1) / 2
volume = 1 - wave * depth / 100
out    = in * volume
```

`sine( )` is a **function**: a machine you put something into and get something out of. What goes in the brackets is its **argument**. So `sine(speed)` goes up and down `speed` times a second. **Hz** is short for hertz, and it only means "times per second".

The awkward part is that a sine goes from −1 to 1, and a volume should go from 0 to 1. So:

1. Add 1. Now it goes from 0 to 2.
2. Divide by 2. Now it goes from 0 to 1.

That's what `(sine(speed) + 1) / 2` is. You'll use it all the time.

Then `volume = 1 - wave * depth / 100`. Try it with real numbers. (Do this whenever a line doesn't make sense, in any language. Pick easy numbers and work it through on paper.) Say DEPTH is 60:

| `wave` is | The sum | `volume` is |
| --- | --- | --- |
| 0 | 1 − 0 × 0.6 | 1, full |
| 0.5 | 1 − 0.5 × 0.6 | 0.7 |
| 1 | 1 − 1 × 0.6 | 0.4, quiet |

So DEPTH is how far down it dips. At 0 it never dips, and you hear nothing happening.

> **Try:** turn SPEED right up to 20. It stops sounding like a wobble and starts to sound rough. Faster still and it would turn into new notes.

## Step 4: add an echo

An echo is the same sound again, later. To do that you need to remember it, and `delay` is a machine for remembering. Something a program remembers from before is called its **state**, and it's the difference between a calculator and a game:

```efx
name   MY EFFECT

knob   SPEED  0.1 to 20    start 4     hz
knob   DEPTH  0 to 100     start 60
knob   ECHO   0.05 to 1    start 0.3   seconds

wave   = (sine(speed) + 1) / 2
volume = 1 - wave * depth / 100
shaky  = in * volume
out    = shaky + delay(shaky, echo) * 0.5
```

`delay(shaky, echo)` is what `shaky` was, `echo` seconds ago. Then we **add** it to what's happening now. Adding two sounds is how you play them at the same time. That's really all mixing is.

The `* 0.5` makes the echo quieter than the original, the way a real one is.

## Step 5: keep it going

A real echo has echoes. The sound comes back, and that bounces again, and again, quieter each time. Give `delay` one more number, and it feeds some of itself back in:

```efx
name   FIRST FX
about  Tremolo and echo, from the tutorial

knob   SPEED  0.1 to 20    start 4     hz
knob   DEPTH  0 to 100     start 60
knob   ECHO   0.05 to 1    start 0.3   seconds
knob   REPEAT 0 to 90      start 40

wave   = (sine(speed) + 1) / 2
volume = 1 - wave * depth / 100
shaky  = in * volume
out    = shaky + delay(shaky, echo, repeat) * 0.5
```

At 40, each repeat is 40% as loud as the one before: 40%, then 16%, then 6%, then gone. At 90 it goes on for a long time.

> **Why does the knob stop at 90?** At 100, every repeat would be as loud as the last, and it would never end. Above 100 each one would be *louder*. That's the howl you get when a microphone is too close to its speaker. It's the same thing: a sound feeding itself.

That's the finished effect. It's in the **Start from** list as First effect.

![FIRST FX on the instrument's screen, in the effects chain: SPEED, DEPTH and ECHO, then REPEAT and MIX](img/tut-first-efx.png)

There's a **MIX** knob you didn't write. Every effect gets one: 0 is the sound without your effect, 100 is all of it.

## When it goes wrong

Finding out why is called **debugging**, and everyone who writes code spends half their time on it. MAGPIE tells you which line, and what it didn't understand. The usual ones:

| It says | What happened |
| --- | --- |
| I don't know VOLUM · did you mean VOLUME? | A spelling mistake |
| ... HAS NO ) TO GO WITH IT | Every `(` needs its own `)` |
| I don't know NOTE · an effect has no notes | `note`, `hit` and `press` are for synths. An effect only has `in` |
| NOTHING COMES OUT | There's no `out =` line |

If you hear nothing wrong but nothing different, make sure the beat is playing, and turn DEPTH up. Still stuck? Put a `#` in front of a line to switch it off (that makes it a **comment**, a note MAGPIE skips), or set `out = shaky` and listen to one part alone.

## Put it on the real thing

1. Press **Save the file**, and you get `mine.efx`. It's plain text.
2. Switch the MPC Sample off and put its SD card in your computer.
3. Copy the file into the **MAGPIE** folder, then **modules**.
4. Put the card back, switch on, and start MAGPIE.
5. Press **KNOB FX**, and turn the ENCODER past the last effect to **+ ADD**. Push it, and find yours in the list, with FILE beside it.

Keep the file name to 11 letters or fewer before the dot.

## Make it yours

Save it first, then call the next one `mine2.efx`, so the version that works is always safe. Change one line and listen:

- **Echo in time with the beat.** `beat` is how long one beat lasts, so use `delay(shaky, beat * 0.75, repeat)` and it will always fit the tempo.
- **Echoes that get darker**, like real ones: `out = shaky + lowpass(delay(shaky, echo, repeat), 1500) * 0.5`
- **An on-and-off chop** instead of a smooth wobble: `wave = if(sine(speed) > 0, 1, 0)`. This is a **condition**: ask a question, and do one thing for yes and another for no
- **A broken robot:** `shaky = crush(in, 4) * volume`
- **A big room on the end:** `out = shaky + reverb(shaky, 4) * 0.4`

Everything else you can use is in [the reference](13-modules.md).

## The same echo in JavaScript

MAGPIE's files are their own small language, and `delay` does a lot for you. Here's what's inside it, written in JavaScript, the language web pages use:

```js
function echo(input, seconds, repeats) {
  const gap = Math.round(seconds * 44100);         // how many numbers ago
  const output = new Float32Array(input.length);
  const memory = new Float32Array(input.length);   // what we've heard
  for (let i = 0; i < input.length; i++) {
    let before = 0;
    if (i >= gap) {                                // is there anything that old yet?
      before = memory[i - gap];
    }
    memory[i] = input[i] + before * repeats / 100;
    output[i] = input[i] + before * 0.5;
  }
  return output;
}
```

You don't have to be able to write this yet. Just see how much of it you can read:

- **`function echo(input, seconds, repeats)`** makes a machine called `echo`, with three arguments.
- **`memory`** is an **array**, a long list of numbers. That's all remembering is.
- **`for (...)`** is a **loop**. Everything between its `{ }` happens once for every number in the sound, 44,100 times a second. MAGPIE runs this loop for you, which is why you never saw it.
- **`if (i >= gap)`** is a **condition**. At the very start there's nothing old enough to repeat yet, so it checks first.
- **`before * repeats / 100`** is your REPEAT knob. It's the same sum you'd have written.

| The idea | In MAGPIE | In JavaScript |
| --- | --- | --- |
| **Variable** | `volume = 1 - wave` | `const volume = 1 - wave;` |
| **Function** | `sine(speed)` | `Math.sin(x)` |
| **Condition** | `if(question, yes, no)` | `if (question) { yes } else { no }` |
| **State** | `delay(...)` | An array you write to now and read from later |
| **Loop** | It's there, but hidden | `for (let i = 0; i < length; i++) { ... }` |
| **Comment** | `# a note` | `// a note` |

To hear it, do [step 7 of the synth tutorial](14-tutorial-synth.md#step-7-the-same-thing-in-a-real-programming-language) first, which makes a page that plays a note. Paste `echo` above the line that begins `document`, then change `makeNote(220, 1.5)` to `echo(makeNote(220, 1.5), 0.3, 40)`.

## The other way: with AI

An AI chatbot can write these, but it has never seen this language, because I made it up for MAGPIE. Ask without explaining and it will invent something that looks right and doesn't work. So you paste in the rules first.

**1. Copy all of this into the chat:**

```text
You're writing a file for MAGPIE, a sampler. It's a small language made for MAGPIE,
so use ONLY what's listed here. Don't invent functions. Reply with one code block.

FILES
A synth ends in .syn and makes sound from notes. An effect ends in .efx and changes
the sound "in". One statement per line. # starts a comment. Capitals don't matter.

LINES
name MY SOUND                               up to 12 letters
about one short line about it
voices 6                                    synths only, 1 to 8
knob TONE 100 to 8000 start 1200 hz         label up to 8 letters, at most 18 knobs
     units: hz, ms, seconds, semitones, db, whole, % (or none)
choice SHAPE SOFT, HARD, WILD               names up to 6 letters, value is 0, 1, 2
something = a sum                           use knobs by their name, in lower case

THE RESULT
out = ...        or both left = ... and right = ... for stereo

GIVEN
synths:  note (Hz)  hit (0-1)  press (0-1)  held (0 or 1)  age (seconds)
effects: in  left  right
both:    time (seconds)  tempo  beat (seconds in one beat)  pi

FUNCTIONS (sound is -1 to 1; amounts, resonance, sustain and repeats are 0 to 100)
sine(hz) saw(hz) triangle(hz) square(hz, width) noise() random()
envelope(attack_ms, decay_ms, sustain, release_ms)          synths only
lowpass(sound, hz, resonance) highpass(...) bandpass(...)
delay(sound, seconds, repeats)   the echo alone; at most 2 s in effects, 0.25 s in synths
reverb(sound, seconds)           the room alone; effects only, at most 2 of them
soft(x) hard(x) fold(x) crush(x, bits) glitch(x, amount)
mix(a, b, amount) smooth(x, ms) hold(x, hz)
semitones(x) decibels(x)         give a number to multiply by
min(a, b) max(a, b) limit(x, lowest, highest) abs(x) sqrt(x) floor(x) round(x) sin(x)
if(question, yes, no)            questions: < > <= >= == != and or not
pick(choice, first, second, ...)
+ - * / ^ and brackets

RULES
- No loops, no functions of your own, no arrays, no "let" or "var", no semicolons.
- Write 2 * x, never 2x.
- noise() and random() take nothing, but still need the brackets.
- Synths get TUNING, ROOT, LEVEL and ENVELOPE knobs by themselves, and effects get MIX.
  Don't add those.
- Keep the result between about -1 and 1. Multiply down when you add sounds together.
- A name used above the line that sets it is its value one sample ago (feedback).

EXAMPLE SYNTH
name GLASS
knob SHINE 0 to 100 start 40
knob FADE 50 to 6000 start 1500 ms
body = sine(note)
top  = sine(note * 3.01) * shine / 100
out  = (body + top) * 0.5 * envelope(2, fade, 0, fade) * hit

EXAMPLE EFFECT
name TREMOLO
knob SPEED 0.1 to 20 start 4 hz
knob DEPTH 0 to 100 start 60
wave = (sine(speed) + 1) / 2
out  = in * (1 - wave * depth / 100)
```

**2. Then describe the effect.** Say what it should sound like, and which knobs you want:

> Make me an .efx that sounds like music from a car driving past with the windows down. One knob for how far away the car is and one for how fast it goes by. Add a short comment to each line saying what it does.

**3. Paste the answer into the box, press Play it, and listen with the beat running.** If there's an error, copy the message and give it back to the AI.

**4. Tell it what you hear.** "The echo's too loud", "it clicks", "I can't hear the second knob doing anything". It can't hear, so it needs you to.

**Ask it to explain any line you don't follow**, and change a number yourself before you ask it to. You'll learn more from turning 0.3 into 0.6 and listening than from a paragraph about it. And if you share something an AI helped you make, say so.

Next: [write a synth](14-tutorial-synth.md), if you haven't yet.
