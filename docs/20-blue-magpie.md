# 20 · A jazz blues, and the organ it needed

**It's on the card.** Open **BLUE MAGPIE** in PROJECT (SHIFT + pad 16) and press PLAY, then take it apart.

[The first song](16-a-whole-track.md) was slow and [the second](19-break-in.md) was loud. This one swings. It's a twelve-bar blues in C with brushes, a walking bass, a vibraphone and an organ. MAGPIE didn't have a good organ, so halfway through I stopped and wrote one. That part is [here](#3-the-organ-that-wasnt-there), and it's a text file you can open and change.

[Listen: the whole song, 1:39](audio/blue-whole-song.mp3)

> **How this was made.** The same way as the other two. Every press was played in the simulator, which runs the same code as the unit, and the audio is MAGPIE's own [export](04-navigation.md#exporting-without-the-sound) with nothing added. `make journey` plays it all again.

## The plan

A blues is twelve bars that go round. Everybody knows where they are, so everybody can take a turn. This is the jazz version, which takes a few more chords to get to the same places:

| | 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| **Bars 1–4** | C7 | F7 | C7 | C7 |
| **Bars 5–8** | F7 | F♯dim | C7 | A7 |
| **Bars 9–12** | Dm7 | G7 | C7, A7 | Dm7, G7 |

One time round is a *chorus*. A small jazz group plays the tune, takes solos over the same twelve bars, and plays the tune again. So that's the song, and each chorus is a scene:

| Part | Bars | What's playing | Scene |
|---|---|---|---|
| Intro | 4 | Brushes and bass | 2 |
| The tune | 12 | Everyone, with the vibraphone in front | 1 |
| Vibes solo | 12 | The band stops for four bars, then comes back | 3 |
| Organ solo | 12 | The speaker speeds up near the end | 4 |
| The tune again | 12 | With an ending | 5 |

## 1. Make room for twelve bars

**Hold ERASE and press SEQ** for a clean start, and **hold TAP TEMPO and turn the ENCODER** to 140.

A track holds 128 steps. At four steps to a beat that's eight bars, and I need twelve. But a jazz rhythm section thinks in eighths, not sixteenths, so I only need two steps to a beat. In **SCENES** (SEQ, SEQ), K2 is SPEED. At **1/2X**, a step is an eighth note and twelve bars are 96 steps.

K3 is SWING, and that's the other half of it. Swung eighths aren't even. The first of each pair is long and the second is late and short, like a heartbeat. 50 is straight and 67 would be exact triplets. I set 64, which leans that way without marching.

![SCENES with SPEED at 1/2X, SWING at 64 and the tempo at 140](img/blue-half-speed.png)

### Brushes

**B3, KITS**, BRUSH TRIO.

![The list of kits with BRUSH TRIO highlighted](img/blue-kits.png)

The open hat is the ride cymbal, and it plays the oldest pattern in jazz: *ding, ding-a, ding, ding-a*. The closed hat is the drummer's left foot, on 2 and 4. The kick is on 1 and 3, but so quietly you'd only miss it if it stopped. Drummers call that feathering. The brush on the snare goes wherever it likes, never in the same place two bars running.

![STEPS: a steady pattern on the open hat, with the closed hat on two and four, and a few soft kicks and snares](img/blue-brushes.png)

[Listen: brushes](audio/blue-brushes.mp3)

## 2. A bass that walks

Track 2, **BASSES**, WOODEN BASS. **16 LEVELS**, SCALE on CHROM so every pad is a half step, and **B1** for an octave down.

A walking bass plays one note on every beat and never repeats itself much. The trick is to stop thinking about chords and think about the *next* one. Beat 1 is the note the chord is named after. Beat 4 is one step away from wherever the next bar starts. The two in between only have to get from one to the other. Bar 9 goes D, F, A, A♭, because bar 10 begins on G and A♭ falls straight into it.

![The bass in STEPS: a line that climbs and falls, with a note on every beat](img/blue-walking.png)

In five places there's an extra soft note on the "and". A bass player's hand does that by itself.

[Listen: with the bass](audio/blue-walking.mp3)

## 3. The organ that wasn't there

Track 3 needs an organ. I went through what's there. **KEYS**, HOUSE ORGAN is a good one, for house.

[Listen: HOUSE ORGAN on the chord I wanted](audio/blue-house-organ.mp3)

It's a wave that sounds like an organ, held still. The sound I had in my head growls when you push it, clicks when you touch it, and goes round and round. So I [wrote one](14-tutorial-synth.md). It took five steps, and each made more difference than I expected.

### One wheel

Inside an electric organ from the 1950s there's a long axle with about ninety steel wheels on it, turning all the time. Each has bumps round its edge, and each spins past a magnet, which makes one plain tone. There are no other sounds in there.

```syn
name   ORGAN 1
voices 8
out    = sine(note) * 0.5 * envelope(2, 100, 100, 30)
```

`envelope(2, 100, 100, 30)` is about as simple as an envelope gets: on in 2 ms, stay at 100, off in 30. An organ note doesn't fade while you hold it. The wheel's still turning.

[Listen: one wheel a key](audio/blue-one-wheel.mp3)

### Nine wheels

Every key is connected to nine wheels, not one. A bar for each, pulled out from 0 to 8, says how loud that wheel is. That's the whole idea of the instrument: you build the tone by adding.

| Bar | Wheel | What it adds |
| --- | --- | --- |
| BAR1 | `note * 0.5` | An octave below: weight |
| BAR2 | `note * 1.5` | A fifth up: the hollow, woody part |
| BAR3 | `note` | The note |
| BAR4 | `note * 2` | An octave up |
| BAR5 | `note * 3` | An octave and a fifth |
| BAR6 | `note * 4` | Two octaves |
| BAR7, BAR8, BAR9 | `* 5`, `* 6`, `* 8` | Sparkle, then whistle, then a scream |

```syn
low    = sine(note * 0.5) * bar1 + sine(note * 1.5) * bar2 + sine(note) * bar3
```

and two more lines like it, for the other six. Players write a setting as nine digits. The first three all the way out and the rest in is `888000000`, and it's on more jazz records than anyone could count. Mine is `888600000`, with a bit of the octave for edge.

[Listen: the same riff with the bars out](audio/blue-bars.mp3)

### A knock and a click

Two accidents make it an instrument.

**The click.** Each key closes nine tiny switches, never all at once, and every one makes a spark of noise. The engineers thought it was a fault and tried for years to get rid of it. Players wouldn't let them, because it tells your ear exactly when the note began.

```syn
tick   = bandpass(noise(), 2600, 20) * 0.001 ^ (age / 0.012) * click / 100
```

`0.001 ^ (age / 0.012)` is a fade. It starts at 1, and 12 thousandths of a second later it's a thousandth of that. Swap in another number and it takes longer.

**The knock.** One more wheel, higher up, that plays only as the note starts and dies in a fifth of a second. On the real thing it's called percussion. It's why a fast organ line sounds like it was hit and not switched on.

```syn
away   = 0.001 ^ (age * 1000 / fades)
thud   = sine(note * pick(at, 2, 3)) * away * knock / 100 * (0.5 + hit)
```

`pick(at, 2, 3)` is the choice between an octave up and an octave and a fifth up. The 3RD is smoother and the 2ND is funkier.

[Listen: with the knock and the click](audio/blue-knock.mp3)

### Valves, and a foot

An organ has no idea how hard you hit it. A player's right foot is on a volume pedal the whole time, and that's where the expression is. It also pushes the amplifier: the louder you ask for, the more it breaks up.

There's no pedal on an MPC. There's pressure, which is better, because it's in the hand that's playing.

```syn
push   = 0.6 + press * 0.7
hot    = 1 + growl / 100 * 3 * push
valve  = soft(sung * push * hot * 0.5) / (0.5 + hot * 0.3)
```

`press` is how hard you're leaning. It makes the sound louder, and because `hot` uses it too, it drives it harder into `soft`, which rounds off what doesn't fit. The division at the end takes back most of the extra level. Without that, more growl would only mean more volume.

[Listen: leaning on the last chord](audio/blue-valves.mp3)

There's one more line in the file that you'll barely notice until it's gone. **SCAN** is the organ's own vibrato: the sound mixed with a copy of itself that slides a little early and a little late, about seven times a second.

### The speaker that goes round

Half of that sound was never the organ. It's a wooden cabinet the size of a washing machine, with a horn on top for the treble and a drum below for the bass, and both of them *spin*. As the horn turns towards you the note is louder and a hair sharp, and as it turns away it's quieter and a hair flat. It's the same thing an ambulance does going past.

That belongs in an effect, because one speaker plays every note at once. It's a second file, `rotary.efx`.

```efx
h_l    = delay(treble, 0.002 - near_l * 0.00035 * deep) * (1 + near_l * 0.45 * deep)
```

`near_l` goes from −1 to 1 as the horn turns. The delay is the distance: closer means the sound arrives sooner, and a delay that's *getting* shorter raises the pitch for as long as it's changing. You don't have to work out the pitch. It happens by itself, for the same reason it does in the room.

The best part is the switch. There are two speeds, and the motors take a moment to get from one to the other.

```efx
horn_s = mix(0.8, 6.7, smooth(speed, takes))
drum_s = mix(0.65, 5.8, smooth(speed, takes * 2.5))
```

The horn is light plastic and the drum is heavy wood, so the drum takes two and a half times as long. For a second or two they disagree, and that's the swoosh organ players use to finish a solo. The picture shows both of them turning.

![ROTARY: two ovals, the horn and the drum, each with a dot for where it's pointing](img/blue-rotary.png)

[Listen: slow, then fast, then slow again](audio/blue-speaker.mp3)

### It's in MAGPIE now

Both are built in: **TONEWHEEL** in the engine list and **ROTARY** in the effects. The files are on the card too, in `MAGPIE/modules`, for when you want a tenth bar.

![The list of engines with TONEWHEEL highlighted, marked FILE](img/blue-engine.png)

**SHIFT + B3** has twelve ways to pull the bars out. I took FUNKY, and the bars are on the second page. The picture is the wave they add up to.

![The first six bars at 8, 8, 8, 6, 0 and 0, with the wave they make](img/blue-drawbars.png)

[The whole organ](#the-whole-file) is at the end of the page.

## 4. Chords that stay out of the way

An organ player behind a soloist is there to *comp*, which is short for accompany. Short chords, off the beat, in the gaps. And no root notes, because the bass has those.

So for C7 I play E, A, B♭ and D. There's no C in it, and next to the bass it's more C than a chord with a C would be. The next one, for F7, is E♭, G, A and C. Every finger moves one or two pads. Nothing jumps, so the ear follows the tune and not my hand.

![The organ in STEPS: short chords, mostly off the beat](img/blue-comping.png)

[Listen: comping](audio/blue-comping.mp3)

## 5. The tune

Track 4, LATTICE with VIBRAPHONE. A phrase, then the same phrase again, then something else to finish: that's how blues words work, and tunes too. It climbs G, A, C to E♭, the note between the major and minor that the blues lives on.

![The tune in STEPS: a phrase that climbs to E flat and falls back](img/blue-head.png)

### A chain worth keeping

It was too clean. The other three sound like they're in a bar, and this sounded like a computer in a bar. I added three effects:

1. **DRIVE**, WARMTH. A little rounding.
2. **WOW**, NEW TAPE. The pitch drifts a tiny amount, as it does on tape.
3. **ROOM**, STUDIO. Walls.

![DRIVE, WOW and ROOM on the vibraphone](img/blue-three.png)

That was the sound of the whole record, so I wanted it on the organ too. On the engine's slot, **B3 is CHAINS**, and the first line is **SAVE THIS CHAIN**. Push, turn for each letter, push for the next, and B3 when it's done.

![CHAINS with SAVE THIS CHAIN at the top of the list](img/blue-save-chain.png)

![Naming it: LATE NIGHT, a letter at a time](img/blue-naming.png)

Then track 3, CHAINS, and there it is. It takes the place of what was there, so I put ROTARY back after it. **That's four effects**, which is as many as a track can have.

![The organ with four effects: DRIVE, WOW, ROOM and ROTARY](img/blue-four.png)

Balance is mostly turning the organ down. It's 3 dB below everything else, a bit to the left, with the vibraphone a bit to the right. MAIN has WARM on it. My first mix had the tracks too hot, so every drum was squashed on its way into the main output. I took all four down 6 dB and turned LEVEL back up at the very end, and the cymbal came back.

[Listen: the tune](audio/blue-head.mp3)

## 6. Stop time

Scene 2 is the intro: the organ and the vibraphone muted. Scene 3 is where someone takes a solo.

There's an old trick for that. The band plays *one note* at the start of each bar and then shuts up. All the space in between belongs to whoever's brave enough. After four bars they come back in, and it feels like a door opening. In STEPS I took everything out of the first 32 steps except the first of each bar.

![The bass in STEPS with only one note at the start of each bar](img/blue-stop-time.png)

### Playing it before I thought about it

I didn't want to write a solo a step at a time. I also didn't want to press record, because then I'd play like someone being recorded.

So I cleared the track, pressed PLAY and just played. The bottom line keeps count.

![SOUND, with the bottom line: SEQ + LOOP: KEEP 67 NOTES YOU PLAYED](img/blue-played.png)

It was a good one. **Hold SEQ, press LOOP**, and it's in the steps, with the timing and how long each note was held. That's [Capture](04-navigation.md#steps--seq).

![The captured solo: 67 notes are steps now](img/blue-captured.png)

[Listen: stop time, and the solo](audio/blue-stop-time.mp3)

## 7. The organ takes one

Scene 4. Track 4 becomes a second TONEWHEEL, on SHOUT (`888000008`, the first three and the very last), with its own ROTARY. The other organ keeps comping underneath, 5 dB lower.

I captured this one the same way. Bars 5 and 6 are something only an organ can do: one hand holds a high C for two whole bars and leans on it, while the other plays underneath.

![The organ solo in STEPS](img/blue-solo.png)

Then the switch. **SEQ + KNOB FX** puts the effect's knobs on the steps. With **SEQ RECORD** on, I pressed PLAY and turned SPEED up as the last four bars came round, then let it down again at the end. Each step keeps the value it had.

![Turning SPEED while it records: the steps under it fill in](img/blue-spinning.png)

[Listen: the organ's chorus](audio/blue-organ.mp3)

## 8. Get out

Scene 5 is the tune again, and it needs to end. In the last bar I took everything out and wrote one chord on the first beat, held until it dies.

![The last bar: one long chord](img/blue-ending.png)

In SCENES, **B1 is SONG**. BARS is 4 for the intro and 12 for the rest, and I tapped the scenes in order.

![The song: 4 bars, then four choruses of 12](img/blue-song.png)

SAVE AS NEW asks for a name now, so I gave it one.

### And one to play with

This isn't in the song. **PAD FX**, then **B3 SETS**, and DUB. Each of the twelve pads is an effect for as long as you hold it, on whichever track you're on, even though this one's chain is full of other things.

![PAD FX SETS with DUB highlighted](img/blue-dub-set.png)

[Listen: the tune, with a hand on the DUB pads](audio/blue-dub.mp3)

It took 1,039 presses, which includes every note.

## What I found on the way

- **A song couldn't have a twelve-bar part.** BARS went 1, 2, 4, 8, 16, 32. That's fine until you play the most common form there is. It has 3, 6, 12 and 24 now.
- **Capture rounded the solo up to sixteen bars.** It doubled the length until the notes fitted, so a solo over twelve bars came out four too long. If the other tracks are going round in twelve, that's what you get now.
- **You couldn't save a chain.** Single effects, yes, and a whole project. Not three effects you like together.
- **PAD BANK does something else in SCENES.** It's the next sixteen scenes there, not the track. It says so in the corner, but I spent a while wondering where my scenes had gone. Press SAMPLE first.

## The whole file

This is `tonewheel.syn`. [Every word it uses](13-modules.md) is on its own page.

```syn
# An organ with spinning wheels: nine plain tones a key, and a bar to pull out for each.
# How it's built: docs, chapter 20.
name   TONEWHEEL
about  Nine bars, a click and a knock
voices 8

knob   KNOCK  0 to 100    start 60   %
choice AT     2ND, 3RD    start 3RD
knob   CLICK  0 to 100    start 35   %
knob   GROWL  0 to 100    start 25   %
knob   SCAN   0 to 100    start 40   %
knob   FADES  60 to 900   start 220  ms

knob   BAR1   0 to 8    start 8    whole
knob   BAR2   0 to 8    start 8    whole
knob   BAR3   0 to 8    start 8    whole
knob   BAR4   0 to 8    start 0    whole
knob   BAR5   0 to 8    start 0    whole
knob   BAR6   0 to 8    start 0    whole
knob   BAR7   0 to 8    start 0    whole
knob   BAR8   0 to 8    start 0    whole
knob   BAR9   0 to 8    start 0    whole

# The nine wheels a key turns. The highest ones fold back an octave when they run out
top    = if(note * 8 > 6000, 0.5, 1)
low    = sine(note * 0.5) * bar1 + sine(note * 1.5) * bar2 + sine(note) * bar3
mid    = sine(note * 2) * bar4 + sine(note * 3) * bar5 + sine(note * 4) * bar6
high   = sine(note * 5 * top) * bar7 + sine(note * 6 * top) * bar8 + sine(note * 8 * top) * bar9
wheels = (low + mid + high) / 8

# The knock: one more wheel, only at the start of the note
away   = 0.001 ^ (age * 1000 / fades)
thud   = sine(note * pick(at, 2, 3)) * away * knock / 100 * (0.5 + hit)

# The click: nine contacts that never close at quite the same moment
tick   = bandpass(noise(), 2600, 20) * 0.001 ^ (age / 0.012) * click / 100

# The scanner: the sound against a copy that keeps sliding a little early and a little late
all    = wheels + thud + tick
slid   = delay(all, 0.0015 + sin(2 * pi * 6.9 * time) * scan * 0.000007)
sung   = mix(all, slid, scan / 2)

# Leaning is the pedal: louder, and into the valves
push   = 0.6 + press * 0.7
hot    = 1 + growl / 100 * 3 * push
valve  = soft(sung * push * hot * 0.5) / (0.5 + hot * 0.3)

out    = valve * envelope(2, 100, 100, 30)

# On the screen: the wave your bars add up to, and the pedal
way    = 2 * pi
picture line (sin(way * x) * bar1 + sin(way * 3 * x) * bar2 + sin(way * 2 * x) * bar3 + sin(way * 4 * x) * bar4 + sin(way * 6 * x) * bar5 + sin(way * 8 * x) * bar6 + sin(way * 10 * x) * bar7 + sin(way * 12 * x) * bar8 + sin(way * 16 * x) * bar9) / 24
picture bar press
```

And `rotary.efx`:

```efx
# A speaker cabinet with a horn and a drum that go round. How it's built: docs, chapter 20.
name   ROTARY
about  A horn and a drum, going round

knob   SPEED  0 to 100    start 0    %
knob   DEPTH  0 to 100    start 70   %
knob   VALVE  0 to 100    start 20   %
knob   HORN   0 to 100    start 55   %
knob   SPREAD 0 to 100    start 80   %
knob   TAKES  200 to 4000 start 900  ms

# The amplifier, and the split: treble to the horn, bass to the drum
warm   = soft(in * (1 + valve / 20)) / (1 + valve / 45)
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

Some things to try:

- Change `0.5`, `1.5` and the rest to other numbers. They don't have to be neat, and a wheel at `2.7` isn't an organ any more, it's a bell.
- Give `tick` a longer fade. At 0.2 it's not a click, it's breath.
- Put ROTARY on something that isn't an organ. It's lovely on a guitar, and strange on drums.
