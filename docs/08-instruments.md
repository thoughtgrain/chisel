# 08 · Instruments

MAGPIE has four instruments in the source slot, and four [slicers](#slicer-shuffle-mosaic-and-crumbs), alongside STREAM, LOOPER, SAMPLER and STRETCH:

| Instrument | What it is | Built for |
| --- | --- | --- |
| **STRIKE** | 8-voice drum synth | Kits, per-voice glitch |
| **LATTICE** | Multi-model synth on microtonal tuning tables | FM, soft pads, piano, plucks |
| **WAVETABLE** | Two animated wavetable oscillators | Moving, morphing tones |
| **SWARM** | A cluster of detuned wavetable oscillators | Thick, noisy, alive stacks |
| **SLICER** | A sample cut at its hits, a piece on each pad | Playing a break your own way |
| **SHUFFLE** | A loop that rearranges itself and stays in time | Breaks that never repeat, or do |
| **MOSAIC** | The pieces sorted by how they sound | Textures out of any recording |
| **CRUMBS** | A granular slicer: each piece as a stream of tiny grains | Slowing, freezing and smearing a hit |

Each one turns a track into an instrument, and the rest of the lane (GRAINS → RESONATOR → DRIVE → ECHO, plus any added effects) still sculpts it, so a drum hit can go through the granular stage the way a sample would.

The first four also have 28 to 32 presets (SHIFT + B3, or [by kind](04-navigation.md#sound--sample) with B3), and the synths share an [ENVELOPE page](04-navigation.md#envelope). If none of them is the instrument you want, [write one](13-modules.md): a text file on the card joins this list.

All four share one idea: **APX**, a single parameter that walks a sound from clean to broken. LATTICE, WAVETABLE and SWARM also share one tuning engine, so every melodic instrument can play in 19-EDO or a gamelan scale.

## APX

APX runs 0–100 through three stages. Each stays in above its own range, so at 100 you have odd tuning *and* glitches.

| APX | Stage | On LATTICE, WAVETABLE, SWARM | On STRIKE |
| --- | --- | --- | --- |
| 0–50 | **TONE** | Every key gets a pitch and a brightness of its own | Every pad gets its own, the accented ones on 9–16 included, and goes further than the synths do |
| 50–75 | **SLIPS** | Now and then a moment of the note repeats | Now and then a hit repeats itself |
| 75–100 | **GLITCH** | Quicker repeats, backwards pieces, half speed and dropouts | Bursts, backwards tails, half speed and dropouts |

**Random, but constant.** TONE picks each key's offset at random, once. Middle C might always be 25 cents flat and a little dark, and the D above it always 8 cents sharp. So a line keeps its strange tuning every time it's played, in every session, and you can learn it and write for it, as with an old piano or a hand-made scale. The offsets come from a hash of the key, so there's nothing to save. They reach a third of a semitone at 30 and up to 70 cents at 50 (175 on drums, which can take it). Each engine has its own set.

```
offset(key)     = hash(key, engine) in -1..1        # the same every time
cents           = offset * 70 * s * sqrt(s)         # s = APX / 50, up to 1; drums x2.5
brightness      = above 1.4 kHz: -70% to +35% * s
```

**Glitches, not noise, and safe for ears.** An earlier version put hiss under the sound in the middle of the knob. It's gone. A glitch only ever replays the note that's sounding, so silence stays silent. It also keeps to a few limits, because random edits at full level can hurt:

- never louder than the note itself was, and each repeat 20% quieter than the last
- dulled above 5 kHz
- every edge faded over 5 ms, so there are no clicks
- no piece shorter than 30 ms, so a fast repeat stays a stutter and never becomes a buzz
- the start of a note is always clean, so the timing of what you play survives

They're tests too, so they can't slip.

**Where it lives:**

- **LATTICE, WAVETABLE, SWARM:** on the engine's own pages, for the whole sound.
- **STRIKE:** **per voice**, so the hats can glitch while the kick stays solid. **APX ALL** is an offset that pushes every voice up or down together.
- **Pressure:** what leaning on a pad does is TOUCH's choice ([Navigation](04-navigation.md#touch)). INTO BREAK sends it to APX on the synths, so pressing harder pushes that one note further out.
- **Randomness:** TONE never changes. The glitches are new every note, unless HOLD is on (the synths' ⬡ action pad): then each key has its own, and they're the same every time too.
- **Mapping:** APX is a normal parameter, so modulators, Perform macros and scenes can all drive it.

## STRIKE: drum synth

An 8-voice drum synth. Each voice has its own model, tuning, envelope and APX, and any of them can be [a sample](#your-own-samples) instead.

### Voices and models

| Voice | Default | Models |
| --- | --- | --- |
| 1 | BD | ANALOG, FM, 808, SUB |
| 2 | SD | NOISE, MODAL, 909, BRUSH |
| 3 | TOM | MODAL, FM, CONGA |
| 4 | RIM | CLICK, WOOD, CLAVE |
| 5 | HH C | METAL, NOISE, FM |
| 6 | HH O | METAL, NOISE, FM |
| 7 | CLAP | BURST, ROOM, SNAP |
| 8 | PERC | ZAP, COWBEL (cowbell), BELL, GLITCH |

Pick a voice with K1 (VOICE) on page 1, with the △ VOICE action pad, or by playing it in Keys: the last voice you play becomes the selected one, so you can hit a pad and immediately tweak it. A pattern or MIDI playing never changes it, so a knob always edits the drum you chose. Page 1 has everything one drum needs, its own LEVEL and APX included.

### Pages

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | VOICE | MODEL | TUNE | DECAY | LEVEL | **APX** |
| 2 | TONE | SNAP | ACCENT | **APX ALL** | SWING | RATCHET |
| 3 | CHOKE | DRIVE | COMP | KIT LVL | | |

TONE and SNAP change meaning with the model. On a BD, TONE is the pitch sweep and SNAP is the click. On hats, TONE is the metal's brightness and SNAP is the attack transient.

### Your own samples

Any of the eight drums can be a sample instead. Hit the drum, press **SAMPLE SELECT**, pick a file and push. While the list is open, the pads pick which drum it's for, so you can fill a kit without leaving.

![A drum that's a sample: its shape in the picture, its name below, and MODEL says SAMPLE](img/kit-drum.png)

A sample is one more MODEL, at the end of that drum's own list. That's the whole difference: turn MODEL and the synth's drum comes back, turn it again and the sample does. Everything else is the drum's, so it works the same on both:

| | On a sample |
| --- | --- |
| Holding the pad | What it does on that drum: a hand damps a kick, a snare rolls, a rim shot bounces. INTO on the TOUCH page picks another |
| Leaning | A louder, faster roll, a tighter damp, a higher bend |
| TUNE | Two octaves either way, by speed, like a tape |
| DECAY | All the way up plays the whole sample. Down from there cuts it short |
| TONE | The middle leaves it alone. Down is darker, up is brighter |
| SNAP | The middle leaves it alone. Down softens the hit, up digs it out |
| APX, EQ, LEVEL, CHOKE, steps and locks | The same |

Stereo samples stay stereo. A kit can be part synth and part samples, each scene can have its own, and the project remembers them all. A **preset** keeps a kit's settings but not its samples, and picking one replaces all eight drums.

RECALL works here too: SHIFT + SAMPLE RECORD puts the last thing the input heard onto the drum you hit last. To get a whole kit out of one loop, see [Tape to kit](04-navigation.md#tape-to-kit).

### Playing it

- **Pads:** 1–8 play the voices, and 9–16 play the same voices accented. NOTE REPEAT works.
- **Steps (SEQ):** 16 steps for the drum you hit last. Hold SAMPLE and hit another to change drum, SHIFT + B3 opens GEN, and SHIFT + PAD 2 / 3 halve or double the length. SHIFT + SEQ is STEP EDIT, one step in detail.
- **Actions:** △ VOICE, □ STEP (jump to Step), ⬡ FILL (pressure sets fill density), ○ TRIG.
- **MIDI:** notes 36–43 on the track's channel play voices 1–8, and 44–51 play them accented.

## LATTICE: microtonal synth

An 8-voice synth with four models and a tuning engine underneath all of them. Page 1 is the sound; page 2 is the tuning.

### Models

The same three macro parameters (TIMBRE, COLOR, MORPH) mean different things per model, so every model is playable from the same row:

| Model | TIMBRE | COLOR | MORPH | Good for |
| --- | --- | --- | --- | --- |
| **FM** | Operator ratio | FM index | Feedback | Bells, glass, bass, electric pianos |
| **SOFT** | Wavetable position | Low-pass cutoff | Ensemble | Pads, strings, washes |
| **KEYS** | Hammer hardness | Tine / string body | Damper and release noise | Piano, EP, toy piano |
| **PLUCK** | Exciter (noise to pick) | Damping | Body size / stretch | Guitar, harp, kalimba, koto |

Switch models with K1 (MODEL) or the △ MODEL action pad. Each model remembers its own settings, the same way the S-4 keeps settings when you switch devices.

### Pages

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | MODEL | TIMBRE | COLOR | MORPH | **APX** | TUNING |
| 2 | ROOT | DRIFT | DETUNE | GLIDE | VOICES | LEVEL |
| ENVELOPE | ENVELOPE | ATTACK | DECAY | SUSTAIN | RELEASE | VELOCITY |

### Tuning tables

| Table | What it is |
| --- | --- |
| 12-TET | Standard equal temperament |
| JUST 5-LIMIT | Pure-ratio intervals |
| PYTHAGOREAN | Stacked pure fifths |
| 19-EDO, 22-EDO, 24-EDO, 31-EDO | Equal divisions of the octave, from smoky to quarter-tone |
| BOHLEN-PIERCE | 13 steps over a 3:1 "tritave", with no octaves at all |
| PELOG, SLENDRO | Gamelan scales |
| HARMONIC 16 | Partials 1–16 of the harmonic series |
| USER .SCL | Any Scala file loaded from the microSD card |

The screen shows each table's short name (JI-5, PYTHAG, BP-13, SLNDRO, HARM16, USER) so it fits a value cell. Pick a table with TUNING, B3 on 16 LEVELS, or the □ TUNING action pad.

**Your own tunings.** Put Scala files (`.scl`) in `MAGPIE/tunings` on the card and pick one with MENU → YOUR TUNINGS. It becomes USER on every synth, and the track you're on switches to it. There are thousands of them [in the Scala archive](https://www.huygens-fokker.org/scala/downloads.html). There's one USER tuning at a time, and a project keeps a copy of the one it uses, so it sounds the same on another card.

**DRIFT** is slow, per-voice pitch wander: a little makes FM sound like old hardware, a lot makes SOFT pads seasick in a good way. APX's first stage is the opposite: it never moves. **DETUNE** spreads unison voices.

### Playing it

- **Pads:** they're 16 consecutive degrees of the table, starting at ROOT on pad 1, until you pick a [scale](04-navigation.md#scales) in 16 LEVELS. In 19-EDO that's most of an octave; in 12-TET, which is where it starts, it's 16 semitones. Degrees that land on a period light full, so you can find home on any tuning. 16 LEVELS adds octaves, on B1 and B2.
- **Steps (SEQ):** 16 note triggers; a step gets the note or chord you last played, and B3 puts its degree on K1.
- **Actions:** △ MODEL, □ TUNING, ⬡ HOLD (latches notes into a drone; pressure sets level), ○ TRIG.
- **MIDI:** incoming MIDI notes are mapped to degrees of the table, so a normal keyboard plays 19-EDO with no setup.

## WAVETABLE: animated wavetable synth

An 8-voice synth with two wavetable oscillators. Each oscillator reads a table at a position, and that position can move on its own under one of 12 animations. BLEND crossfades the two oscillators. It uses LATTICE's tuning tables, and has APX like every MAGPIE synth.

### Pages

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | TABLE A | POS A | TABLE B | POS B | BLEND | ANIMATE |
| 2 | A.RATE | **APX** | TUNING | ROOT | DETUNE | OCTAVE |
| ENVELOPE | ENVELOPE | ATTACK | DECAY | SUSTAIN | RELEASE | LEVEL |

### Tables and animations

- **Tables:** GLASS, VOCAL, PULSE, FORMNT (formant), BELL, METAL, ORGAN, NOISE, and USER, which is your own.
- **Your own wavetables:** put `.wav` files in `MAGPIE/wavetables` and pick one with MENU → YOUR WAVETABLES. The file is single waves end to end, 2048 samples each, which is what most synths export; one short wave on its own works too. POS moves through them. They're trimmed to the harmonics the table can play cleanly, and the project keeps its own copy.
- **Animations** (ANIMATE), each moving the table position over time at A.RATE: SCAN, BOUNCE, STEP, DRIFT, SPIRAL, RANDOM, WOBBLE, SWEEP, RISE, FALL, PULSE, CHAOS.

The animation is the motion; APX is the damage. Together they cover "alive" and "falling apart" with two controls in the same row.

### Playing it

- **Pads and STEPS:** as LATTICE, on the same tuning tables.
- **Actions:** △ TABLE (next table on oscillator A), □ TUNING, ⬡ HOLD (drone latch), ○ TRIG.

## SWARM: detuned wavetable stack

A thick synth built from a cluster of detuned wavetable oscillators around one main oscillator. The motion and noise are the point, so they're all on page 1:

- **SWARM** sets how many oscillators are in the cluster (1–16).
- **DETUNE** sets how far apart they drift.
- **NOISE** adds breath under the stack.
- **ANIMATE** and **A.RATE** move the table position, so the stack never sits still.
- **APX** takes it from lush to broken.

### Pages

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | TABLE | POS | ANIMATE | A.RATE | SWARM | DETUNE |
| 2 | NOISE | **APX** | TUNING | ROOT | OCTAVE | BLEND |
| 3 | PHASE M | RETRIG |  |  |  |  |
| ENVELOPE | ENVELOPE | ATTACK | DECAY | SUSTAIN | RELEASE | LEVEL |

BLEND balances the main oscillator against the swarm. PHASE M lets the main one push the others' phase around, for an edge without a filter. RETRIG restarts the oscillators' phase on every note (ON) or lets them run free (OFF), which is where most of the movement comes from.

### Playing it

- **Pads and STEPS:** as LATTICE, on the same tuning tables. Detuned stacks in a just-intonation table beat much more slowly, which sounds very different from 12-TET.
- **Actions:** △ TABLE, □ TUNING, ⬡ HOLD, ○ TRIG.

## SLICER, SHUFFLE, MOSAIC and CRUMBS

Four ways to cut a sample up. They all start with a built-in drum loop, so there's something to play straight away. SAMPLE SELECT loads one of yours, and it stays when you change from one of them to another.

**From the tape.** Press something with LOOP, then pick one of these on the same track, and the loop on the tape goes into it. Play a beat, press it, and cut it up. SHIFT + − puts it back.

Each has about 20 [presets](04-navigation.md#sound--sample), sorted into BREAKS and TEXTURES. They set how the sample is cut and played, never which sample, so you can try them all on yours.

**How it finds the cuts.** A hit is a moment that's suddenly louder than what came just before it, and stays louder. The sample is listened to twice, once whole and once with only the top of it, because a hat over a ringing kick hardly changes how loud the whole thing is. Each hit is kept with how sure it is, and **SENSE** decides how sure is enough. That's why you can turn SENSE while it plays: the listening happened once, when the sample loaded. If nothing in a sample is struck, like a pad or a voice, you get sixteen equal pieces.

### SLICER: the plain one

![SLICER: the loop with a line at every cut, and the piece you're playing in white](img/cut-piece.png)

The pieces are on the pads in order. Each plays at its own speed whatever the tempo is, so nothing is stretched. OCT + in 16 LEVELS is the next sixteen, up to 64.

| | |
| --- | --- |
| SLICES | HITS cuts where it's struck. 4 to 64 cuts it into equal pieces |
| SENSE | Up finds quieter hits. Down keeps the sure ones |
| PITCH | Up or down two octaves. Speed goes with it, like tape |
| PLAY | SLICE plays the piece to its end. HELD stops when you let go. ON carries on past the end, through the rest of the sample |
| LEVEL | How loud |
| FILL | What happens when a piece ends before the next one starts. OFF is silence, RING goes back and forth over its last moment as it dies away, LOOP goes round while you hold it |
| SMOOTH | How long a piece takes to give way, at its end or when another one stops it. Short is crisp, long is soft |
| ATTACK | How long it takes to come in |
| CHOKE | ONE: a new piece stops the last, like a real break. OFF: they overlap |
| REVERSE | How often a piece plays backwards |
| VELOCITY | How much softer a soft hit is |
| MOVE | Every cut, earlier or later, up to 30 ms. For when they land a hair late |

**MENU → SLICES TO STEPS** writes the loop as steps: a piece each, where it was hit, with its timing. PLAY sounds like the loop, but now the tempo is yours and every piece can be moved, swapped or taken out. Slower than the original there are gaps between the pieces, and that's what FILL is for. SHIFT + − undoes it.

![The loop as steps: one for each hit, over two bars](img/cut-steps.png)

[Listen: a break as steps](audio/cut-slicer.mp3)

### SHUFFLE: the loop, rearranged

![SHUFFLE: a block for each piece, in the order it's playing them. The loop as it was would be a straight climb](img/cut-shuffle.png)

It plays by itself when the song does. Turn everything on the first page to 0 and it's the loop, at your tempo. Then turn up what you want to happen to it.

The picture is what it's playing, left to right. How high a block is says how far into the sample that piece comes from, so the loop as it was is a straight climb. A hollow block is backwards, a split one repeats, and a gap is a skip.

| | |
| --- | --- |
| SWAP | How often a piece is swapped for another. Mostly it's one from the same place in another beat, so a kick tends to land where a kick was |
| REPEAT | How often a piece is a roll of two, three or four |
| REVERSE, SKIP | How often it's backwards, or not there |
| SEED | Which shuffle. The same number always gives the same one, so if you like it, it's yours to keep. **B2 NEW SEED** picks another |
| PIECES | How many to a bar |
| BARS | How long the loop is. AUTO guesses from its length and the tempo |
| KEEP | What it never touches: the first beat, every beat, or beats 1 and 3. That's what stops it from falling apart |
| EVERY | How many times round before the shuffle repeats. NEVER keeps going |
| DROP | How often a piece is an octave down |
| SMOOTH | How one piece gives way to the next. Two that follow each other in the loop anyway aren't cut at all, so what's left alone sounds left alone |
| FILL, PITCH | As on SLICER |

**Hold a pad** and it sticks on that piece. **Lean** and it stutters two, four, then eight times as fast. Let go and the loop is where it would have been.

[Listen: the same break in SHUFFLE](audio/cut-shuffle.mp3)

### MOSAIC: sorted by ear

![MOSAIC: a column for each piece, dark to bright, with the ones it's playing lit](img/cut-texture.png)

It forgets where the pieces were and puts them in order of what they sound like. Pad 1 is the darkest, pad 16 the brightest. Hold one and it keeps playing pieces near it, so a drum loop becomes a rustle and a voice becomes a crowd. Lean, and they come twice, then four times as often.

| | |
| --- | --- |
| SORT | BRIGHT, LOUD, LONG, or PLACE, which is where they were |
| SPREAD | How far from the pad's own piece it looks for others |
| RATE | How often, in time with the song |
| SIZE | How much of each piece you hear |
| SCATTER | How far out of tune each one may land |
| REVERSE, WIDTH | How often it's backwards, and how wide they're spread between left and right |
| SENSE | As on SLICER. More pieces, finer sorting |
| ATTACK, FADE | Long ones turn the pieces into a wash |

[Listen: pads 1, 5, 9, 13 and 16, held one after another](audio/cut-mosaic.mp3)

### CRUMBS: grains

![CRUMBS holding a piece, with a dot for every grain](img/cut-crumbs.png)

On a sampler, slowing a sound down also makes it lower, because it's the same recording read more slowly. CRUMBS pulls those apart. It plays each piece as a stream of short overlapping *grains*. SPEED is how fast the starting point moves through the piece, and PITCH is how fast each grain is read. So a snare can last four seconds at its own pitch, or go up an octave and stay as short as it was.

In the picture each dot is a grain. Left to right is where in the sample it's reading, and it climbs as it goes from its start to its end.

| | |
| --- | --- |
| SPEED | +100 is as recorded, +50 half as fast, 0 stands still, and below 0 goes backwards. **B2 FREEZE** stops it wherever it is |
| GRAIN | How long each grain is. Long ones are smooth, and under about 20 ms they turn into a buzz |
| SMOOTH | Lets each grain start a little early or late, wherever it best continues the one before. Two copies of a wave that don't line up cancel each other, and that's what makes grains sound rough. At 0 you get all of that |
| SPRAY | How far from the starting point each grain may land. A little hides the seams, a lot is a cloud |
| PITCH | Up or down two octaves, and the length stays the same |
| STRAY | How often a grain is taken from one of the pieces nearby instead |
| AT ONCE | How many grains overlap. 1 has gaps in it, 8 is thick |
| DRIFT | How far out of tune each grain may be |
| SLICES, SENSE | As on SLICER |
| PLAY | HELD goes round the piece until you let go. SLICE goes through it once. ON carries on into the rest of the sample |
| REVERSE, WIDTH | How often a grain is backwards, and how wide they're spread |
| ATTACK, FADE | How it starts and ends. With ATTACK at 0 the first grain keeps its hit, so a drum still sounds like one |

**Lean** and the grains spread out, then start straying into the pieces around it. With SPEED at 100 and SPRAY, STRAY and DRIFT at 0, the grains add back up to the sample exactly, so everything you hear beyond that is something you turned up.

[Listen: pads held in HALF SPEED, FROZEN and THE WHOLE STREET](audio/cut-crumbs.mp3)
