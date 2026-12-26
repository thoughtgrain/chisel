# 14 · Tutorial: write a synth

By the end of this you'll have made a synthesizer. Not a preset, an actual instrument that didn't exist before, with knobs you named, playing on real hardware or in your browser.

You don't need to know any code, and you don't need to be good at maths. I'll explain each idea when we get to it. It takes about half an hour, and there's sound after the first five minutes.

You'll also have learned a good part of what programming is. MAGPIE's files are their own small language, but the ideas in them are in every language there is, and I'll give you the proper name for each one as it comes up. At the end you'll [make the same sound in JavaScript](#step-7-the-same-thing-in-a-real-programming-language), the language web pages are written in.

There are two ways to do it. **By hand** is most of this page, and it's how you'll understand what you made. **With AI** is [at the end](#the-other-way-with-ai), and it goes much better once you've done the first part.

## Setup

**You need one thing: a web browser.** On a computer is easiest, because there's typing.

1. Open the [playable MAGPIE](https://thoughtgrain.github.io/magpie/play/). It's the real thing, running in the page.
2. Press **Start sound**, at the top right.
3. Scroll down to **Write your own**.

![The Write your own box: a list to start from, a file name, Play it, Save the file, and a large box of text](img/tut-editor.png)

That big box is where you write. **Play it** puts what's in the box onto the instrument above. Then play the pads by clicking them, or with your keyboard: the bottom row, **Z X C V**, is the lowest four notes.

If you have an MPC Sample with MAGPIE on it, you'll copy your file over [near the end](#put-it-on-the-real-thing). You don't need it to learn.

> **Turn your volume down first.** When you make up your own sounds, some of them will be louder than you expect.

## Step 1: one line

Clear the box, so it's empty. Set the file name to `mine.syn`. (`.syn` is short for synth.) Type this:

```syn
out = sine(note)
```

Press **Play it** and play some pads.

You made a synth. It's one line long. Here's what it says.

**Sound is something wobbling.** When you pluck a guitar string it wobbles back and forth, that pushes the air, and the air pushes your eardrum. A speaker does it on purpose: MAGPIE tells it where to be, 44,100 times every second. 1 is as far forward as it goes, −1 is as far back, 0 is the middle.

**How fast it wobbles is the note.** Slow is low, fast is high. We count wobbles per second and call them **hertz**, or Hz. The A that orchestras tune to is 440 Hz.

So, reading the line:

- `note` is a number MAGPIE gives you: how many times a second to wobble for the pad you hit.
- `sine( )` is a machine. You put a speed in the brackets and a smooth wobble comes out. A machine like this is called a **function**, and what you put in the brackets is its **argument**.
- `out =` means "this is what goes to the speaker".

## Step 2: change its shape

The *speed* of the wobble is the note. The *shape* of it is the character: it's why a flute and a trumpet playing the same note don't sound the same.

![Three waves: a sine is a smooth hill, a saw is a ramp that drops, a square jumps between two levels](img/tut-waves.svg)

Change `sine` to `saw`, and press **Play it**:

```syn
out = saw(note)
```

Buzzy, isn't it? A smooth shape is a plain sound. Sharp corners make a bright one. Try `square` and `triangle` too, then come back to `saw`. It has the most in it, which matters for the next step.

> **Why start with the harshest one?** Making a synth sound is like carving. You start with a lot and take away what you don't want. You can't carve something out of a block that's too small.

## Step 3: carve it, and make a knob

```syn
name   MY SYNTH

knob   TONE  100 to 8000  start 1200  hz

wave   = saw(note)
out    = lowpass(wave, tone)
```

Press **Play it**. Now look at the screen on the instrument: it says **MY SYNTH**, and there's a **TONE**. Hold a note, and drag **K1**, the left of the three knobs under the screen, up and down.

There are three new ideas here.

**A variable.** `wave = saw(note)` makes the wobble and calls it `wave`, so the next line can use it. You can call it anything: `wave`, `buzz`, `potato`. A name for something you worked out is called a **variable**. Use names that will make sense to you next week. That one habit is most of the difference between code you can come back to and code you can't.

**A filter.** `lowpass(wave, tone)` lets the low part of the sound through and holds back the high part. It's what a wall does to the music next door: you hear the bass and not the words. `tone` is where it starts holding back.

**An input.** The `knob` line says: call it TONE, it goes from 100 to 8000, it starts at 1200, and it's in hertz. Then the word `tone` in a sum is wherever the knob is right now. Your program doesn't know what it'll be, and it works anyway. Code that answers to somebody else is the interesting kind.

## Step 4: give the note a life

At the moment a note is on or off, like a doorbell. Real sounds change as they go. A piano is loud at once and then fades. A violin swells.

The shape of a note's loudness is called its **envelope**, and it has four parts:

![An envelope: it rises during attack, falls during decay, stays level at sustain while the pad is held, and falls to nothing during release](img/tut-envelope.svg)

- **Attack:** how long it takes to get loud
- **Decay:** how long it takes to settle down from there
- **Sustain:** how loud it stays while you hold on
- **Release:** how long it takes to disappear when you let go

```syn
name   MY SYNTH

knob   TONE  100 to 8000  start 1200  hz
knob   FADE  20 to 4000   start 500   ms

wave   = saw(note)
softer = lowpass(wave, tone)
out    = softer * envelope(5, 400, 60, fade)
```

The first two numbers and the last are in **milliseconds** (ms). There are a thousand in a second, so 5 is a snap and 500 is half a second. Sustain is a percentage: 60 means it settles at 60% as loud.

**Why is it multiplied?** This is the one bit of maths that matters, and you know it already. Anything times 1 is itself. Anything times 0 is nothing. Anything times a half is half as big. So multiplying a sound by a number is a **volume control**, and the envelope is a hand turning it: 0, up to 1, down to 0.6, back to 0.

`envelope` takes four arguments instead of one, separated by commas, and **the order matters**. Swap the first and the last and you'd have a completely different instrument.

Change the numbers and see. `envelope(800, 400, 60, fade)` creeps in. `envelope(0, 150, 0, 150)` is a pluck.

> MAGPIE also puts an **ENVELOPE** knob on every synth, on the page after your own knobs. B2, the middle button above the screen, goes there. Try BELL, or LOOP. You get it for nothing.

## Step 5: make it wobble

Singers don't hold a note dead still, and it's part of why they sound alive. Let's shake the pitch, five times a second.

```syn
name   MY SYNTH

knob   TONE   100 to 8000  start 1200  hz
knob   WOBBLE 0 to 100     start 20
knob   FADE   20 to 4000   start 500   ms

shake  = sine(5) * wobble / 100
pitch  = note * semitones(shake)
wave   = saw(pitch)
softer = lowpass(wave, tone)
out    = softer * envelope(5, 400, 60, fade)
```

`sine(5)` is the same machine as in step 1. At 5 wobbles a second it's far too slow to hear as a note, but it's perfect as a hand slowly turning something else. This trick is everywhere in synths, and it's called an **LFO**, a low frequency oscillator.

Now take that first line in pieces. Programmers do this all day: when a line looks like too much, work out one bit of it at a time.

- `sine(5)` goes between −1 and 1.
- The knob goes from 0 to 100, so `wobble / 100` goes from 0 to 1.
- Multiply them and you have a wobble the knob can turn up and down. At 0 it's gone.

`semitones(shake)` turns that into musical steps. A semitone is the gap between two keys next to each other on a piano, so at full, the pitch goes one key up and one key down.

> **Save a version before you experiment.** Press **Save the file**, then change the name to `mine2.syn`. Now you can break anything you like, because the one that works is safe. Professionals do exactly this, with a tool called **git**.

> **Try:** put `sine(5)` somewhere else. What does `lowpass(wave, tone + sine(2) * 800)` do? (It's the start of dubstep.)

## Step 6: make it answer your hands

MAGPIE tells you two things about the finger on the pad: `hit` is how hard it landed, and `press` is how hard it's leaning now. Both go from 0 to 1.

This is the finished synth. It's also in the **Start from** list, as First synth:

```syn
name   FIRST SYNTH
about  The one from the tutorial
voices 6

knob   TONE   100 to 8000  start 1200  hz
knob   WOBBLE 0 to 100     start 20
knob   FADE   20 to 4000   start 500   ms

shake  = sine(5) * wobble / 100
pitch  = note * semitones(shake)
wave   = saw(pitch)
softer = lowpass(wave, tone + press * 4000, 25)
out    = softer * envelope(5, 400, 60, fade) * hit
```

- `* hit` at the end is that volume control again. A soft tap is quiet and a hard one is loud.
- `tone + press * 4000` opens the filter as you lean. Not leaning adds 0. Leaning as hard as you can adds 4000 Hz.
- The `25` in `lowpass` is **resonance**. It makes the edge of the filter ring a little. Turn it up to 80 and move TONE.
- `voices 6` means six notes can sound at once.

![FIRST SYNTH on the instrument's screen: its picture, and the knobs TONE, WOBBLE and FADE, with TUNING, ROOT and LEVEL below](img/tut-first-syn.png)

TUNING, ROOT and LEVEL are there as well. You didn't write those. Every synth gets them.

## When it goes wrong

It will, and that's normal. I made mistakes in this one too. Finding out what's wrong is called **debugging**, and it's at least half of programming, for everyone, always.

![A mistake: the line with the problem is highlighted, and below it says Line 11: I don't know pich, did you mean pitch?](img/tut-mistake.png)

MAGPIE tells you which line and what it didn't understand. The usual ones:

| It says | What happened |
| --- | --- |
| I don't know PICH · did you mean PITCH? | A spelling mistake. Names have to match exactly |
| ... HAS NO ) TO GO WITH IT | Every `(` needs its own `)`. Count them |
| PUT A * BETWEEN A NUMBER AND A NAME | On paper `2x` means 2 times x. Here you write `2 * x` |
| NOTHING COMES OUT | There's no `out =` line |

When you can't see it, don't stare at the whole thing. **Make it smaller.** Put a `#` in front of a line to switch it off (a line starting with `#` is a **comment**: MAGPIE skips it, so it's also where you leave notes to yourself). Or set `out = wave`, and listen to one part alone. When it works again, the last thing you took out is where the problem is.

If there's no message but there's no sound either, check that you pressed **Start sound**, then turn TONE up.

## Put it on the real thing

1. Press **Save the file**. You get `mine.syn` on your computer. It's plain text, so you can open it in Notepad or TextEdit.
2. Switch the MPC Sample off and put its SD card in your computer.
3. Copy the file into the **MAGPIE** folder, then **modules**.
4. Put the card back, switch on, and start MAGPIE.
5. Press **SAMPLE**, the top left button, to be sure you're on SOUND. Then press **B3**, the right button above the screen. Your synth is in the list, with FILE beside it. Turn the ENCODER, the large dial to the right of the pads, to reach it, and push.

Keep the file name to 11 letters or fewer before the dot.

## Make it yours

Change **one thing at a time** and listen. If you change three and it sounds wrong, you won't know which one did it.


- **Two waves, slightly apart.** This is how you get a big sound: `wave = (saw(pitch) + saw(pitch * 1.006)) * 0.5`
- **An octave below:** add `square(pitch / 2) * 0.4` to it. Halving the speed is always exactly an octave.
- **Dirt:** `out = soft(softer * 4) * envelope(5, 400, 60, fade) * hit`
- **A robot:** `wave = saw(pitch) * sine(note * 1.5)`

Then rename it, because it isn't mine any more. Everything else you can use is in [the reference](13-modules.md).

## Step 7: the same thing in a real programming language

Everything above was in MAGPIE's own language. It does one big thing for you without saying so, and now you can see what.

A sound is 44,100 numbers every second. You wrote `wave = saw(note)` once, but something had to work it out 44,100 times. In most languages you'd ask for that yourself, and it's called a **loop**.

Open Notepad or TextEdit (in TextEdit, choose Format → Make Plain Text first). Paste this in, save it as `sound.html`, and double-click the file. It opens in your browser, with a Play button:

```html
<!DOCTYPE html>
<meta charset="utf-8">
<title>My sound</title>
<button id="play">Play</button>
<script>
const RATE = 44100;                       // numbers per second

function saw(hz, time) {                  // our own saw machine
  const turns = hz * time;                // how many wobbles so far
  return 2 * (turns - Math.floor(turns)) - 1;
}

function makeNote(hz, seconds) {
  const sound = new Float32Array(RATE * seconds);   // a list of numbers, all 0
  for (let i = 0; i < sound.length; i++) {          // go through every one
    const time = i / RATE;
    const wave = saw(hz, time);
    const volume = 1 - time / seconds;              // fades from 1 to 0
    sound[i] = wave * volume * 0.2;
  }
  return sound;
}

document.getElementById("play").onclick = () => {
  const speaker = new AudioContext({ sampleRate: RATE });
  const sound = makeNote(220, 1.5);
  const buffer = speaker.createBuffer(1, sound.length, RATE);
  buffer.copyToChannel(sound, 0);
  const player = speaker.createBufferSource();
  player.buffer = buffer;
  player.connect(speaker.destination);
  player.start();
};
</script>
```

It looks like much more, but you know most of it already:

| The idea | In MAGPIE | In JavaScript |
| --- | --- | --- |
| **Variable**: a name for something you worked out | `wave = saw(note)` | `const wave = saw(hz, time);` |
| **Function**: a machine you can use | `saw(note)` | `saw(hz, time)` |
| **Arguments**: what you give it, in order | `lowpass(wave, tone)` | `makeNote(220, 1.5)` |
| **Input**: something that isn't decided yet | `knob TONE 100 to 8000` | A slider on the page |
| **Comment**: a note for people | `# like this` | `// like this` |
| **Expression**: a sum that gives an answer | `wave * envelope(...)` | `wave * volume * 0.2` |

And three things are new:

- **A loop.** `for (let i = 0; i < sound.length; i++)` means: start `i` at 0, keep going while it's less than the length, add 1 each time. Everything between the `{ }` happens again for every number. MAGPIE runs this loop for you.
- **Your own function.** `function saw(hz, time) { ... }` is how a machine gets made. You write it once and use it as often as you like. `return` is what comes out.
- **An array.** `sound` is a list of numbers, 66,150 of them for a second and a half. `sound[i]` is number `i` in the list. Computers start counting at 0.

**Now change it.** 220 is the note, so try 110 or 440. Then swap the saw for a sine: `const wave = Math.sin(2 * Math.PI * hz * time);`. You'll recognise the sound.

If that was fun, you're ready for a proper JavaScript course. You already know what variables, functions, arguments, loops and arrays are *for*, and that's usually the hard part.

## The other way: with AI

An AI chatbot can write these files, but there's a catch: it has never seen this language, because I made it up for MAGPIE. Ask it for "a MAGPIE synth" and it will invent something that looks right and doesn't work. So first you teach it, by pasting in the rules.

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

**2. Then say what you want to hear.** Describe the sound, not the code. A good request says what it's like, what it should do when it's played, and which knobs you want:

> Make me a .syn that sounds like a music box in a cold room. It should be brighter when I hit it harder, and leaning on the pad should make it shimmer. Give me three knobs. Add a short comment to each line saying what it does.

**3. Paste its answer into the box and press Play it.** If there's an error, copy the message and give it back: *"It says: Line 7, there's no function called chorus."* It's quite normal for it to take two or three goes.

**4. Listen, and say what's wrong in your own words.** "Too harsh", "it ends too suddenly", "the shimmer's too fast". The AI can't hear it. You're the only one in this conversation with ears, so that part is your job.

**Four things worth knowing:**

- **It's a second pair of hands, not a replacement for yours.** You decide what it should do, check whether it did, and work out what to change. That's the job, whoever does the typing.
- **Ask it to explain.** "What does line 6 do?" is the best question you can ask. If you've done the steps above you'll follow the answer, and next time you'll change it yourself.
- **It will be confident when it's wrong.** If it uses a word that isn't in the rules, it made it up.
- **Say how you made it.** If you share something an AI helped with, mention it. Nobody minds, and people like to know.

Next: [write an effect](15-tutorial-effect.md).
