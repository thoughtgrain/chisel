# 21 · Tutorial: write a drum

You're going to make a drum out of nothing: a small wooden block called TOCK. When it's done, it takes the place of one drum in a kit, and the other seven stay as they are.

You don't need to know any code. I'll explain each idea when we get to it, and give you the proper name for the ones that are in every programming language. If you've done [the synth tutorial](14-tutorial-synth.md) some of it will be familiar, but a drum is shorter, so this is a good one to start with. It takes about fifteen minutes. There's also [a way to do it with AI](#the-other-way-with-ai) at the end.

[Listen: what you're making, on its own and then in a beat](audio/tut-drum-beat.mp3)

## Setup

1. Open the [playable MAGPIE](https://thoughtgrain.github.io/magpie/play/) in a web browser.
2. Press **Start sound**, at the top right.
3. Click **pad 4**, on the bottom row, or press **V** on your keyboard. That's the RIM, and it's the drum you're going to replace. MAGPIE puts your drum on the last one you hit.
4. Scroll down to **Write your own**, clear the box, and set the file name to `tock.drm`. (`.drm` is short for drum.)

> **Turn your volume down first.** Drums are short, but they start loud.

## Step 1: a sound that dies away

```drm
fade = 0.5 ^ (age / 0.01)
out  = sine(900) * fade
```

Press **Play it**, then hit pad 4.

[Listen: step 1](audio/tut-drum-1.mp3)

It's two lines long and it's already a drum. It works because most drums are the same two things: **something that wobbles, and how fast it stops.**

- `sine(900)` is the wobble. It goes back and forth 900 times a second, and that's its pitch. We count wobbles per second in **hertz**, or Hz.
- `age` is a number MAGPIE gives you: how long ago the drum was hit, in seconds. It starts at 0 and goes up.
- `out =` is what goes to the speaker.

The first line is the interesting one. `^` means "to the power of", which is multiplying a number by itself. Half, times half, times half gets small very quickly. So that line says: **every hundredth of a second, be half as loud as you were.**

![Loudness falling from full: a half after one hundredth of a second, a quarter after two, an eighth after three, and close to nothing after ten](img/tut-drum-fade.svg)

That's how things really go quiet. A drum, a bell and a plucked string all lose the same share of what's left, over and over, instead of the same amount each time. It's why a straight line down sounds fake.

Then `sine(900) * fade` multiplies them. Multiplying a sound by a number is a **volume control**, and `fade` is a hand turning it down.

> **Try:** change `0.01` to `0.1`. The same drum is now a bell. Put it back, and change `900` to `200`. Now it's nearly a tom. You've just found the two numbers that matter most.

## Step 2: make it wood

It sounds like a beep, because a sine wave is one single pitch and nothing real is that tidy. Hit a piece of wood and it bends in several ways at once, each with its own pitch.

```drm
fade = 0.5 ^ (age / 0.01)
wood = sine(900) + sine(1480)
out  = wood * fade * 0.5
```

[Listen: step 2](audio/tut-drum-2.mp3)

`wood` is a name for something you worked out, so the next line can use it. That's called a **variable**, and you can call it anything.

**Why 1480?** Because it doesn't fit. In a flute or a string the extra pitches are neat multiples, like 900, 1800 and 2700, and your ear hears them as one musical note. Wood, metal and skin don't do that. 1480 isn't a multiple of 900, so your ear stops hearing a note and starts hearing a *thing*.

**Why `* 0.5`?** Two sounds added together can be twice as loud. When you add things up, turn the result down.

> **Try:** change `1480` to `1800`, exactly double. It turns back into a beep. Then try `1350`, `2130` and `2500`, and listen to what each one is made of.

## Step 3: the knock

Something had to hit it. The first moment of a real drum is a stick or a hand landing, and that has no pitch at all.

```drm
fade  = 0.5 ^ (age / 0.01)
wood  = sine(900) + sine(1480)
knock = noise() * 0.5 ^ (age / 0.0004)
out   = (wood * fade + knock) * 0.4
```

[Listen: step 3](audio/tut-drum-3.mp3)

`noise()` is hiss: every pitch at once, like rain. (The brackets are empty because it doesn't need to know anything, but they still have to be there.) On its own it's nothing like a stick. But look at the number. It halves every 0.0004 seconds, so it's gone before you could notice it as a separate sound.

You don't hear it as hiss. You hear the block get *harder*. Ears decide what something is made of mostly from its first few thousandths of a second.

> **Try:** change the last line to `out = knock` and listen to it alone. Then put it back. Listening to one part at a time is how you find out what each one does.

## Step 4: connect the knobs

A synth's file makes its own knobs. A drum's doesn't have to, because STRIKE already has them. You read them by name:

| Name | What you get |
| --- | --- |
| `tune` | TUNE, as something to multiply by. 1 is as you wrote it, 2 is an octave up |
| `decay` | How long DECAY is set to, in seconds, like `age` |
| `tone`, `snap` | TONE and SNAP, from 0 to 100. What they do is up to you |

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

Press **Play it**, hit pad 4, and look at the instrument's screen. **MODEL** says TOCK. Now turn the knobs while you hit it.

![STRIKE's first page with MODEL set to TOCK, on the RIM](img/tut-tock.png)

Here's what changed:

- **`name` and `about`** are what the list on the unit calls it.
- **`sine(900 * tune)`** means the TUNE knob moves both pitches together, so it stays the same piece of wood, only bigger or smaller.
- **`tone / 100`** turns a knob that goes from 0 to 100 into a number from 0 to 1, which is a volume. So TONE is how much of the second pitch there is.
- **`snap / 100`** does the same for the knock.
- **`set DECAY 90`** says where a knob starts when the drum is picked. Leave one out, and it stays where it was.

And `ring` is the old `fade`, written another way. `0.001` is a thousandth, which is as good as silent. So `0.001 ^ (age / decay)` says: **be silent by the time DECAY is up.** On the screen DECAY is in milliseconds, thousandths of a second, so 90 is 0.09 of a second. Now the number on the knob means something. The knock works the same way, and it's gone in 0.004 seconds.

That's TOCK, and it's finished. Everything from here is extra.

## Step 5: never the same twice

Hit a real block ten times and you get ten slightly different sounds. Hit yours, and you get the same one ten times. Your ear notices, and it's a big part of what makes a drum machine sound like one.

```drm
name   TOCK
about  A wooden block

set    DECAY 90
set    TONE  40

spot   = 0.97 + random() * 0.06
ring   = 0.001 ^ (age / decay)
wood   = sine(900 * tune * spot) + sine(1480 * tune) * tone / 100
knock  = noise() * 0.001 ^ (age / 0.004) * snap / 100 * hit
out    = (wood * ring + knock) * 0.4
```

[Listen: eight hits of step 4, then eight of step 5](audio/tut-drum-5.mp3)

`random()` picks a new number between 0 and 1 each time the drum is hit. So `0.97 + random() * 0.06` lands somewhere between 0.97 and 1.03, which moves the first pitch by up to 3% either way. The second one stays still. That's close to what happens when the stick lands in a slightly different place.

`hit` is how hard the pad was struck, from 0 to 1. STRIKE already makes a harder hit louder. Multiplying the knock by it too means a soft hit is mostly wood and a hard one is mostly stick.

> Small numbers are the trick here. Change `0.06` to `0.6` and it's a different drum every time, which is fun but no use in a beat.

## When it goes wrong

Finding out why is called **debugging**, and everyone who writes code spends half their time on it. MAGPIE tells you which line, and what it didn't understand. The usual ones:

| It says | What happened |
| --- | --- |
| I don't know RIGN · did you mean RIGHT? | A spelling mistake. The suggestion is a guess, and here it's a wrong one |
| NOISE needs ( ) after it | It's `noise()`, with the brackets |
| ... has no ) to go with it | Every `(` needs its own `)` |
| Nothing comes out | There's no `out =` line |
| I don't know NOTE · a drum has TUNE | `note` is for synths. A drum's pitch is a number of yours, times `tune` |
| A drum's knobs are TUNE, DECAY, TONE and SNAP | You wrote a `knob` line. Drums use STRIKE's |
| Not in a drum: add an effect to the track | `delay` and `reverb` are too much work for eight drums at once. Put the effect on the track instead |

**If a different drum changed**, you hit another pad after pad 4. Hit pad 4 and press Play it again. To get a drum back, hit it and turn **MODEL** to one of STRIKE's own.

**If you hear nothing**, DECAY or SNAP may be at 0, or something is being multiplied by nothing.

## Put it on the real thing

1. Press **Save the file**, and you get `tock.drm`. It's plain text.
2. Switch the MPC Sample off and put its SD card in your computer.
3. Copy the file into the **MAGPIE** folder, then **modules**.
4. Put the card back, switch on, and start MAGPIE.
5. On a STRIKE track, hit the drum you want to replace, then press **B3**, the right button above the screen. Yours is in the list, marked **ONE DRUM**. Turn the ENCODER, the large dial to the right of the pads, to reach it, and push.

Keep the file name to 11 letters or fewer before the dot. When you like the kit, [save it as a preset](04-navigation.md#sound--sample). It keeps your drum, and so does a project.

## Make it yours

Save it first, then call the next one `tock2.drm`, so the version that works is always safe. Each of these is one or two lines. Swap them in, and keep the rest:

- **A cowbell:** `wood = sine(560 * tune) + sine(845 * tune)`, and turn DECAY up to 300.
- **A kick.** A kick's pitch falls as it starts, so give it a pitch that falls: `drop = 50 + 200 * 0.5 ^ (age / 0.015)`, then `wood = sine(drop * tune)`. DECAY 400.
- **A hat.** Forget the wood and keep only the top of the hiss: `out = highpass(noise(), 7000 * tune) * ring * 0.4`. DECAY 50.
- **A snare** is a drum and a hiss together: `wires = highpass(noise(), 1500) * 0.001 ^ (age / 0.15) * snap / 100`, then add it in: `out = (wood * ring + wires) * 0.4`, with the wood at 190 and 330.
- **Lean on it to bend it:** `press` is how hard you're leaning, from 0 to 1. Try `sine(900 * tune * (1 + press * 0.5))`, and hold DECAY up at 600 so there's time to.

When you want to see how far it can go, open **Shaker** or **Swish** from the list above the box. They're the same idea with more lines, and [this page](20-blue-magpie.md) goes through how they were made. Everything else you can use is in [the reference](13-modules.md#one-drum).

If you'd like to know what this looks like in a language like JavaScript, the synth tutorial [does that at the end](14-tutorial-synth.md#step-7-the-same-thing-in-a-real-programming-language). A drum there is the same loop with your four lines inside it.

## The other way: with AI

An AI chatbot can write these, but it has never seen this language, because I made it up for MAGPIE. Ask without explaining and it will invent something that looks right and doesn't work. So you paste in the rules first.

**1. Copy all of this into the chat:**

```text
You're writing a drum for MAGPIE, a sampler. It's a small language made for MAGPIE,
so use ONLY what's listed here. Don't invent functions. Reply with one code block.

THE FILE
It ends in .drm and is ONE drum: one hit, from start to silence. One statement per
line. # starts a comment. Capitals don't matter.

LINES
name MY DRUM                 up to 12 letters
about one short line about it
set DECAY 90                 where a knob starts. Only TUNE, DECAY, TONE and SNAP
something = a sum            gives it a name to use below

THE RESULT
out = ...                    one sound, never left and right

GIVEN
age     seconds since the hit
tune    multiply every pitch by it (1 is as written, 2 an octave up)
decay   how long DECAY is, in seconds
tone    0 to 100, yours to use
snap    0 to 100, yours to use
hit     how hard, 0 to 1. The drum is already louder for a harder hit
press   how hard it's being leaned on, 0 to 1
held    1 while the pad is down, 0 after
time tempo beat pi

FUNCTIONS (sound is -1 to 1; resonance is 0 to 100)
sine(hz) saw(hz) triangle(hz) square(hz, width) noise() random()
lowpass(sound, hz, resonance) highpass(...) bandpass(...)
soft(x) hard(x) fold(x) crush(x, bits)
mix(a, b, amount) smooth(x, ms) hold(x, hz)
semitones(x) decibels(x)     give a number to multiply by
min(a, b) max(a, b) limit(x, lowest, highest) abs(x) sqrt(x) floor(x) round(x) sin(x)
if(question, yes, no)        questions: < > <= >= == != and or not
+ - * / ^ and brackets

RULES
- No knob, voices, sample, choice or picture lines. No note, delay, reverb or glitch.
- No loops, no functions of your own, no arrays, no "let" or "var", no semicolons.
- Write 2 * x, never 2x. noise() and random() take nothing, but still need the brackets.
- It has to die away by itself. Multiply by 0.001 ^ (age / decay), which is
  silent when DECAY is up. (On screen DECAY is in ms: set DECAY 90 is 0.09 s.)
- random() is one new number for each hit. noise() is hiss.
- Keep it under about 20 lines, and the result between -1 and 1.

EXAMPLE
name TOCK
about A wooden block
set DECAY 90
set TONE 40
ring  = 0.001 ^ (age / decay)
wood  = sine(900 * tune) + sine(1480 * tune) * tone / 100
knock = noise() * 0.001 ^ (age / 0.004) * snap / 100
out   = (wood * ring + knock) * 0.4
```

**2. Then describe the drum.** Say what it's made of, what hits it, and how long it rings:

> Make me a .drm that sounds like a fingernail tapping an empty glass bottle. TONE should be how full the bottle is, and SNAP how hard the nail is. Add a short comment to each line saying what it does.

**3. Hit the pad you want to replace, paste the answer into the box and press Play it.** If there's an error, copy the message and give it back to the AI.

**4. Tell it what you hear.** "It rings too long", "it sounds like plastic", "SNAP doesn't do anything". It can't hear, so it needs you to.

**Ask it to explain any line you don't follow**, and change a number yourself before you ask it to. And if you share something an AI helped you make, say so.

Next: [write a synth](14-tutorial-synth.md), or [an effect](15-tutorial-effect.md) to put your new drum through.
