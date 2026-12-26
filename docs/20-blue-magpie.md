# 20 · A jazz blues, and the band it needed

**It's on the card.** Open **JAZZ BLUES** in PROJECT (SHIFT + pad 16) and press PLAY, then take it apart. (Up to v0.7.2 it was called BLUE MAGPIE.)

[The first song](16-a-whole-track.md) was slow and [the second](19-break-in.md) was loud. This one is late at night. It's in C minor, with an organ out in front, a double bass, a vibraphone that only answers, and brushes that drag a little behind everyone.

MAGPIE didn't have an organ I liked, or a wooden bass, or a shaker, or a soft enough brush. So I wrote all four as text files while I made the song. Those parts are on this page too, and the files are on the card for you to change.

[Listen: the whole song, 2:39](audio/blue-whole-song.mp3)

> **How this was made.** The same way as the other two. Every press was played in the simulator, which runs the same code as the unit, and the audio is MAGPIE's own [export](04-navigation.md#exporting-without-the-sound) with nothing added. `make journey` plays it all again.

> **Finding the controls.** I name a button the way it's printed. **SAMPLE** and **SEQ** are the top row on the left side, and **KNOB FX** is just below SEQ. **SHIFT** and **PAD BANK** are side by side above the slider. **B1, B2 and B3** are above the screen, and **K1, K2 and K3** are the knobs under it. **The ENCODER** is the large dial to the right of the pads, with **−** and **+** below it. Under those is **SEQ RECORD**, and then **PLAY** in the corner. **LOOP** and **16 LEVELS** are the second row on the right side. Pad 1 is bottom left and pad 16 top right. The rest is in [Where everything is](12-the-panel.md).

## The plan

My first go was a twelve-bar blues. It was correct, and it was dull: everyone played all the time, at the same volume, until it stopped. So before touching anything I wrote down what should *happen*.

| Part | What happens | Scene |
|---|---|---|
| Beginning | The organ alone and low down, with a soft shuffle under it | 5 |
| First time round | The tune, still low. The bass comes in | 3, 4 |
| Second time | Everyone. The vibraphone answers, and the organ goes up an octave at last | 1, 2 |
| The climb | Eight bars that get louder, a hit, and then **nothing at all** | 6, 7 |
| After it | Vibraphone, brushes, and a lot of air | 8 |
| Last time | What's left of the tune | 9, 10 |
| End | One chord, going away | 11 |

Each scene is four bars, and no scene is used twice. That's why it doesn't sound like a loop.

## 1. Drums that drag

**Hold ERASE and press SEQ** for a clean start, then **hold TAP TEMPO and turn the ENCODER** to 100.

### Twelve in a bar

This isn't counted in fours. Each beat splits into *three*, so a bar is twelve small beats: **1** 2 3 **4** 5 6 **7** 8 9 **10** 11 12. Play the first and third of every three, long then short, and that's a shuffle. You don't need SWING for it, because the swing is already in the counting.

In **SCENES** (SEQ, SEQ), K2 is SPEED. At **1/2X** a step is one of those small beats, so four bars are **48** steps. Set LENGTH to that first. A new drum track keeps the length it has, which is 16, and I lost most of a take finding that out.

![SCENES with SPEED at 1/2X and the tempo at 100](img/blue-half-speed.png)

### A shaker that wasn't there

**B3, KITS**, BRUSH TRIO is a good start, but it has no shaker. Hit pad 8, press **B3 ENGINE**, and there's one in the list marked **ONE DRUM**.

![The engine list on a drum track, with SHAKER marked ONE DRUM](img/blue-shaker-list.png)

It replaces that one drum and leaves the other seven alone. It's a text file, `shaker.drm`, and I wrote it in three tries:

1. **Just noise.** It sounded like a drum machine.
2. **Noise inside a box.** I put it behind a wooden wall, and lost the shaker along with the hiss.
3. **Lots of small things.** That's what a shaker is. There's a soft *rush*, which is all the beads together, and a few single beads you can pick out on top.

```drm
rush   = lowpass(bandpass(noise(), wall, 4) * grain, wall * 1.6)
knock  = if(noise() > 0.994, noise(), 0)
```

The second line is the beads. `noise()` is a new random number every sample, between −1 and 1. It's only above 0.994 about three times in a thousand, so what's left is a click now and then. Put those through a narrow filter and each one rings like a seed hitting wood.

It also uses `random()`, which picks a new number for each hit. How long the shake takes, how long it rattles and how bright it is all move a little, so no two are the same.

[Listen: the shaker](audio/blue-shaker.mp3)

### A brush made of wire

The kit's own brush has a lot of drum in it, and at this speed the drum hummed under everything. **SWISH** is a second file for pad 2, and it's nearly all wire. The main idea is one line:

```drm
drag   = limit(age / grow, 0, 1) * fall
```

A stick hits, so its sound starts at its loudest. A brush *arrives*. `grow` is about 25 thousandths of a second, and that short ramp is the whole difference between a tap and a swish.

![STRIKE with SWISH on the second drum](img/blue-swish.png)

### Behind the beat

**SHIFT + TAP TEMPO** opens METRONOME, and REC QUANTIZE goes to OFF. Then I played it by hand.

Lazy isn't slow. The kick is nearly on time, the ride and shaker are a hair late, and the brush on beats two and four is the latest of all, by about 35 thousandths of a second. If everyone's late together, that's only a slower start. It's the *difference* that leans back.

![STEPS: the shaker on every step, the brush on two and four, a ride in between and a few soft kicks](img/blue-drums.png)

The lightest shaker notes are the ones between the long and the short. I held each of those steps and set **CHANCE** to 50%, so about half of them play each time round.

![A step held, with CHANCE at 50%](img/blue-chance.png)

[Listen: the shuffle](audio/blue-drums.mp3)

## 2. A bass made of wood

Track 2, **BASSES**, WOODEN BASS. That's **UPRIGHT**, another file. A string on its own is a dull sound. What you hear in a double bass is the box, so most of the file is about that: four places where the wood rings, and a knock that comes back a moment later, at a different time on each side.

![UPRIGHT: WARMTH, WOOD and FINGER, with RING, BRIGHT and MWAH below](img/blue-upright.png)

WOOD is how much of the box you hear. MWAH is the string touching the fingerboard, which makes the middle of the note open up late.

**16 LEVELS** with SCALE on CHROM makes every pad a half step, and **B1** twice takes it down two octaves. A bass line has one job, which is to get to the next chord. So the first note of each bar is the chord's own, and the last is a half step or a fifth away from wherever it's going. The rest is taste, and it's different in every scene.

![The bass in STEPS: long notes, with a few short ones leading into the next bar](img/blue-bass-steps.png)

[Listen: with the bass](audio/blue-bass.mp3)

## 3. The organ that wasn't there

Track 3 needs an organ. **KEYS**, HOUSE ORGAN is a good one, for house.

[Listen: HOUSE ORGAN on the chord I wanted](audio/blue-house-organ.mp3)

It's a wave that sounds like an organ, held still. The sound I had in my head is smooth and round, has a small pluck at the front, and turns slowly in the air. So I [wrote one](14-tutorial-synth.md).

### One wheel

Inside an electric organ from the 1950s there's a long axle with about ninety steel wheels on it, turning all the time. Each has bumps round its edge, and each spins past a magnet, which makes one plain tone. There are no other sounds in there.

```syn
out    = sine(note) * 0.5 * envelope(6, 100, 100, 55)
```

An organ note doesn't fade while you hold it, so the envelope is on in 6 ms, stays at 100, and is off in 55.

[Listen: one wheel](audio/blue-one-wheel.mp3)

### Nine bars

Every key is connected to nine wheels, not one. A bar for each, pulled out from 0 to 8, says how loud that wheel is. That's the whole idea of the instrument: you build the tone by adding.

| Bar | Where it is | What it adds |
| --- | --- | --- |
| BAR1 | An octave below | Weight |
| BAR2 | A fifth up | The hollow, woody part |
| BAR3 | The note | The note |
| BAR4 | An octave up | Edge |
| BAR5 | An octave and a fifth | A reed |
| BAR6 | Two octaves | Shine |
| BAR7, BAR8, BAR9 | Higher still | Sparkle, then whistle, then a scream |

The first three are most of the sound of jazz organ. This is all three, all the way out.

[Listen: three bars](audio/blue-three-bars.mp3)

### The pluck

One more wheel, higher up, plays only as the note starts and is gone in a fifth of a second. On the real thing it's called percussion. It's why an organ line sounds like it was played and not switched on.

```syn
away   = 0.001 ^ (age * 1000 / fades)
```

`0.001 ^ (something)` is a fade. It starts at 1, and by the time that something reaches 1, it's a thousandth of what it was. Swap in another number and it takes longer.

[Listen: with the pluck](audio/blue-pluck.mp3)

### Why my chords were dirty

One note sounded right. Four together sounded like a fight.

[Listen: a chord, the first way](audio/blue-rough-chord.mp3)

I found three things wrong, and each one is something the real machine gets right by accident.

**Every key had its own wheels.** On the real one there's a single wheel for each pitch, and every key that needs it uses that one. Mine each started their own when I pressed the key, a little out of step and a little out of tune with each other, so they beat. The fix is `wheel()`. It's a sine that was already turning before the note began, so two notes that need the same one are exactly together.

```syn
fifth  = semitones(7)
low    = wheel(note * 0.5) * bar1 * bottom + wheel(note * fifth) * bar2 * quint + wheel(note) * bar3
```

The tuning is in there too. A perfect fifth is 1.5 times the note, but the G on a keyboard isn't *quite* 1.5 times the C. `semitones(7)` is the keyboard's.

**Every key was as loud as the first.** A real organ sags a little as you add notes. `keys` is how many are down, and each one takes a bit from the others. Most of it comes off the low bars, because low notes close together are what growls.

```syn
share  = 1 / (1 + (keys - 1) * 0.22)
```

**The way out was bending it.** MAGPIE rounded everything off at the output, however quiet. That's fine for one sound. With four at once it makes new notes out of the gaps between them, and nobody played those. This wasn't the organ's fault at all, so it's fixed for everything. Now it leaves the sound alone until it's nearly full, and there's a [LIMIT](04-navigation.md#mix--mute) knob if you want the old way back.

[Listen: the same chord now](audio/blue-smooth-chord.mp3)

### The speaker that goes round

Half of that sound was never the organ. It's a wooden cabinet the size of a washing machine, with a horn on top for the treble and a drum below for the bass, and both of them *spin*. As the horn turns towards you the note is louder and a hair sharp, and as it turns away it's quieter and a hair flat. It's the same thing an ambulance does going past.

That belongs in an effect, because one speaker plays every note at once. It's another file, `rotary.efx`.

```efx
h_l    = delay(treble, 0.002 - near_l * 0.00035 * deep) * (1 + near_l * 0.45 * deep)
```

`near_l` goes from −1 to 1 as the horn turns. The delay is the distance: closer means the sound arrives sooner, and a delay that's *getting* shorter raises the pitch for as long as it's changing. You don't have to work out the pitch. It happens by itself, for the same reason it does in the room.

There are two speeds, and the motors take a moment to get from one to the other. The horn is light and the drum is heavy, so for a second or two they disagree. That's the swoosh.

![ROTARY: two ovals, the horn and the drum, each with a dot for where it's pointing](img/blue-rotary.png)

[Listen: slow, then fast, then slow again](audio/blue-speaker.mp3)

### They're all in MAGPIE now

**TONEWHEEL** and **UPRIGHT** are in the engine list, **ROTARY** is in the effects, and **SHAKER** and **SWISH** are in the list on any STRIKE drum.

![The list of engines with TONEWHEEL highlighted, marked FILE](img/blue-engine.png)

I started from the preset NIGHT SHIFT, and pushed BAR1 all the way in on the second page. The bass is already down there, and two things in the same place only hide each other.

![The first six bars at 0, 3, 8, 0, 0 and 0, with the wave they make](img/blue-drawbars.png)

## 4. A tune nobody wrote down

I had one small idea, which is two notes together, *dah, dah*, falling a half step at a time. I didn't want to write a tune out of it a step at a time. I also didn't want to press record, because then I'd play like someone being recorded.

So I pressed PLAY and just played. The bottom line keeps count.

![SOUND, with the bottom line: SEQ + LOOP: KEEP 44 NOTES YOU PLAYED](img/blue-played.png)

**Hold SEQ, press LOOP**, and it's in the steps, with the timing and how long each note was held. That's [Capture](04-navigation.md#steps--seq).

![The captured take: 44 notes are steps now](img/blue-captured.png)

Three things made it sound played and not typed:

- **The organ is on 1X**, twice as fine as the drums, with a LENGTH of 96. That's room for quick runs between the small beats.
- **It stops.** There's a gap in nearly every bar. A player has to breathe, even an organist.
- **It's different every time.** I played a new take for each scene. The idea comes back bent, or backwards, or only half of it.

![The organ in STEPS: pairs of notes, a run, and a gap](img/blue-tune.png)

[Listen: the tune](audio/blue-tune.mp3)

## 5. A vibraphone that waits

Track 4, LATTICE with VIBRAPHONE. It has one rule, which is to play only when the organ doesn't. The first bar is empty.

### A chain worth keeping

The organ had ROTARY and then a small **ROOM**, and together they sounded like a place. I wanted the vibraphone in the same place. On the engine's slot, **B3 is CHAINS**, and the first line is **SAVE THIS CHAIN**. Push, turn for each letter, push for the next, and B3 when it's done.

![CHAINS with SAVE THIS CHAIN at the top of the list](img/blue-save-chain.png)

![Naming it: LATE NIGHT, a letter at a time](img/blue-naming.png)

Then track 4, CHAINS, and there it is, marked YOURS. After it I added **TAPE DLY** and **WOW**, for a sound that's a bit further away and a bit worn. **That's four effects**, which is as many as a track can have.

![The vibraphone with four effects: ROTARY, ROOM, TAPE DLY and WOW](img/blue-four.png)

Balance was one decision: the organ is the singer. It's at +4 and everything else is under it.

![MIX with the organ at plus 4](img/blue-mix.png)

[Listen: all four](audio/blue-all.mp3)

## 6. Less, then more, then nothing

Every other scene is a copy with something changed. **Tap an empty pad in SCENES** and it keeps where you are as a new one.

**The beginning** is the organ an octave down on its own, with the shuffle barely there. If the start is already the loudest, highest thing in the song, there's nowhere to go.

[Listen: the beginning](audio/blue-beginning.mp3)

**The climb** uses the preset SHOUT, and the bass plays every small beat. The speaker speeds up too. **SEQ + KNOB FX** puts the effect's knobs on the steps, and with **SEQ RECORD** on, I turned SPEED up as it played and let it down at the end. Each step keeps the value it had.

![Turning SPEED while it records: the steps under it fill in](img/blue-spinning.png)

Then one hit, and most of a bar of silence. I left every step after it empty, on every track. The ROOM rings for a moment and then there's nothing, and that's the loudest part of the song.

[Listen: the climb, and the stop](audio/blue-climb.mp3)

**After it**, nobody shouts. The vibraphone comes back by itself with the brushes.

[Listen: after the stop](audio/blue-quiet.mp3)

## 7. Let it go

The last chord bothered me. An organ doesn't fade. It's on until you let go, so it hung there at full volume and then fell off a cliff.

So I faded it by hand. LEVEL is on the organ's third page. With **SEQ RECORD** on, I waited for the chord and turned it down over about four seconds, slowly at first. Afterwards, with recording off, I put LEVEL back, because the steps before the chord follow the knob.

![LEVEL turned all the way down while it records](img/blue-fading.png)

[Listen: the ending](audio/blue-ending.mp3)

In SCENES, **B1 is SONG**. BARS is 6 for each, because four of *my* bars are six of MAGPIE's, which always counts in fours. Then I tapped the scenes in order.

![The song: eleven parts of six bars](img/blue-song.png)

## What I found on the way

- **Chords were rough on every synth**, not only this one. That was the output, and it's why there's a LIMIT now.
- **Capture on a new drum track only kept 16 steps.** That's on purpose, because a drum loop usually is that long. Set LENGTH first if yours isn't.
- **Pressing the pad of the scene I was in threw away my mix.** It puts the scene back the way it was, which is handy if you meant it. It asks first now.
- **You couldn't save a chain.** Single effects, yes, and a whole project. Not a few effects you like together.

## The files

[Every word they use](13-modules.md) is on its own page. This is the shaker, `shaker.drm`:

```drm
# A shaker: seeds in a wooden shell. How it's built: docs, chapter 20.
name   SHAKER
about  Seeds in a wooden shell

set    DECAY 130
set    TONE  50
set    SNAP  40

# A shake has two halves. The seeds slide away from you, then land on the far side
throw  = 0.018 + (100 - snap) * 0.0003 + random() * 0.01
slide  = limit(age / throw, 0, 1) ^ 2 * 0.6 * (age < throw)
land   = (age >= throw) * 0.001 ^ ((age - throw) / (decay * (0.8 + random() * 0.4)))

# Lean, and it keeps going round
stir   = press * (0.3 + 0.2 * sin(age * 40))
move   = smooth(slide + land + stir * held, 12 - snap / 12)

# The rush of all of them together, with most of its top still there
grain  = 0.7 + 0.3 * smooth(abs(hold(noise(), 420)), 1)
wall   = (2300 + tone * 34) * tune * (0.92 + random() * 0.16)
rush   = lowpass(bandpass(noise(), wall, 4) * grain, wall * 1.6)

# And the ones you can pick out: now and then a single seed knocks on the wood
knock  = if(noise() > 0.994, noise(), 0)
seeds  = bandpass(knock, wall * 1.1, 45) * 11 + bandpass(knock, 2300 * tune, 50) * 11

# The shell answers at two notes of its own, under everything
shell  = bandpass(noise() * 0.35 + knock * 3, 520 * tune, 35) * 0.35 + bandpass(noise() * 0.35 + knock * 3, 1180 * tune, 35) * 0.5
out    = highpass(rush * 1.35 + seeds + shell, 300) * move * 1.75
```

The brush, `swish.drm`:

```drm
# A wire brush on a coated head: a soft tap, then the wires drag. Quiet hits are nearly all wire
name   SWISH
about  A wire brush, dragged

set    DECAY 260
set    TONE  40
set    SNAP  30

# It arrives rather than hits, and never at quite the same speed
grow   = 0.018 + random() * 0.014
fall   = 0.001 ^ (age / (decay * (0.85 + random() * 0.3)))
drag   = limit(age / grow, 0, 1) * fall

# A hundred wires over a rough skin
rough  = 0.75 + 0.25 * smooth(abs(hold(noise(), 700)), 1)
wires  = lowpass(highpass(noise(), 600), (2200 + tone * 45) * tune) * rough

# The tap at the front, and a trace of the drum
tap    = lowpass(noise(), 2200 * tune) * 0.001 ^ (age / 0.018) * snap / 100
skin   = sine(178 * tune) * 0.001 ^ (age / 0.06) * 0.08
out    = (wires * drag + tap + skin) * 0.9
```

The organ, `tonewheel.syn`:

```syn
# An organ with spinning wheels: nine plain tones a key, and a bar to pull out for each.
# How it's built: docs, chapter 20.
name   TONEWHEEL
about  Nine bars and a pluck
voices 8

knob   PLUCK  0 to 100    start 70   %
choice AT     2ND, 3RD    start 3RD
knob   FADES  60 to 900   start 200  ms
knob   SCAN   0 to 100    start 45   %
knob   CLICK  0 to 100    start 8    %
knob   GROWL  0 to 100    start 0    %

knob   BAR1   0 to 8    start 8    whole
knob   BAR2   0 to 8    start 8    whole
knob   BAR3   0 to 8    start 8    whole
knob   BAR4   0 to 8    start 0    whole
knob   BAR5   0 to 8    start 0    whole
knob   BAR6   0 to 8    start 0    whole
knob   BAR7   0 to 8    start 0    whole
knob   BAR8   0 to 8    start 0    whole
knob   BAR9   0 to 8    start 0    whole

# Nine wheels a key. They never stop turning, so two keys that need the same one share it,
# and they're tuned like the keys are. The highest ones fold back an octave when they run out
top    = if(note * 8 > 6000, 0.5, 1)
fifth  = semitones(7)
third  = semitones(4)

# Every key you add takes a little from the others, and most from the low bars, or a chord growls
more   = limit((keys - 1) / 3, 0, 1)
bottom = 1 - more * (1 - limit(note / 330, 0.25, 1))
quint  = bottom * (1 - more * 0.6)
share  = 1 / (1 + (keys - 1) * 0.22)

low    = wheel(note * 0.5) * bar1 * bottom + wheel(note * fifth) * bar2 * quint + wheel(note) * bar3
mid    = wheel(note * 2) * bar4 + wheel(note * 2 * fifth) * bar5 + wheel(note * 4) * bar6
high   = wheel(note * 4 * third * top) * bar7 + wheel(note * 4 * fifth * top) * bar8 + wheel(note * 8 * top) * bar9
wheels = (low + mid + high) / 8 * share

# The pluck: one more wheel, only at the start of the note, with a shorter one an octave over it
away   = 0.001 ^ (age * 1000 / fades)
bite   = 0.001 ^ (age / 0.045)
struck = note * pick(at, 2, 2 * fifth)
thud   = (wheel(struck) * away + wheel(struck * 2) * bite * 0.4) * pluck / 42 * (0.6 + hit * 0.7) * share

# The click: nine contacts that never close at quite the same moment. A little goes a long way
tick   = lowpass(noise(), 3000) * 0.001 ^ (age / 0.007) * click / 100 * share

# The scanner: the sound against a copy that keeps sliding a little early and a little late
all    = lowpass(wheels * (1 + bite * pluck / 140) + thud + tick, 5200)
slid   = delay(all, 0.0015 + wheel(6.9) * scan * 0.000007)
sung   = mix(all, slid, scan / 2)

# Leaning is the pedal: louder. GROWL is the valves, and at 0 they aren't there at all
pedal  = sung * (0.6 + press * 0.7)
hot    = 1 + growl / 100 * 3 * (0.6 + press * 0.7)
valve  = soft(pedal * hot * 0.5) / (0.5 + hot * 0.3)
clean  = pedal * 0.62

out    = mix(clean, valve, growl * 4) * envelope(6, 100, 100, 55)

# On the screen: the wave your bars add up to, and the pedal
way    = 2 * pi
picture line (sin(way * x) * bar1 + sin(way * 3 * x) * bar2 + sin(way * 2 * x) * bar3 + sin(way * 4 * x) * bar4 + sin(way * 6 * x) * bar5 + sin(way * 8 * x) * bar6 + sin(way * 10 * x) * bar7 + sin(way * 12 * x) * bar8 + sin(way * 16 * x) * bar9) / 24
picture bar press
```

And the speaker, `rotary.efx`:

```efx
# A speaker cabinet with a horn and a drum that go round. How it's built: docs, chapter 20.
name   ROTARY
about  A horn and a drum, going round

knob   SPEED  0 to 100    start 0    %
knob   DEPTH  0 to 100    start 70   %
knob   VALVE  0 to 100    start 0    %
knob   HORN   0 to 100    start 55   %
knob   SPREAD 0 to 100    start 80   %
knob   TAKES  200 to 4000 start 900  ms

# The amplifier, which stays out of it at 0, and the split: treble to the horn, bass to the drum
warm   = mix(in, soft(in * (1 + valve / 20)) / (1 + valve / 45), valve * 4)
bass   = lowpass(lowpass(warm, 800), 800)
treble = highpass(highpass(warm, 800), 800)

# Two motors. The drum is heavy, so it takes longer to get there
horn_s = mix(0.8, 6.7, smooth(speed, takes))
drum_s = mix(0.65, 5.8, smooth(speed, takes * 2.5))
a      = 2 * pi * ramp(horn_s)
b      = 2 * pi * ramp(drum_s)
wide   = spread / 100 * pi / 2
deep   = depth / 100

# Coming towards you it's early and loud, and going away it's late and quiet
near_l = sin(a)
near_r = sin(a + wide)
h_l    = delay(treble, 0.002 - near_l * 0.00035 * deep) * (1 + near_l * 0.45 * deep)
h_r    = delay(treble, 0.002 - near_r * 0.00035 * deep) * (1 + near_r * 0.45 * deep)
d_l    = bass * (1 + sin(b) * 0.3 * deep)
d_r    = bass * (1 + sin(b + wide) * 0.3 * deep)

left   = d_l * (1.5 - horn / 100) + h_l * (0.5 + horn / 100)
right  = d_r * (1.5 - horn / 100) + h_r * (0.5 + horn / 100)

# On the screen: the horn on the left and the drum on the right, and where they're pointing
picture left  dim line sqrt(x * (1 - x)) * 1.9
picture left  dim line 0 - sqrt(x * (1 - x)) * 1.9
picture right dim line sqrt(x * (1 - x)) * 1.9
picture right dim line 0 - sqrt(x * (1 - x)) * 1.9
picture left  dot 0.5 + near_l * 0.48, 0.5 + sin(a + pi / 2) * 0.47
picture right dot 0.5 + sin(b) * 0.48, 0.5 + sin(b + pi / 2) * 0.47
```

`upright.syn` is on the card with them, in `MAGPIE/modules`.

Some things to try:

- Change `0.994` in the shaker to `0.98`. That's more beads. At `0.9995` it's a rain stick.
- Give SWISH a DECAY of 900 and hit it once a bar.
- Change the numbers inside `wheel()`. They don't have to be neat, and a wheel at `note * 2.7` isn't an organ any more, it's a bell.
- Put ROTARY on something that isn't an organ. It's lovely on a guitar, and strange on drums.
