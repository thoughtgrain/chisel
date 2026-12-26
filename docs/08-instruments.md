# 08 · Instruments

An instrument is what makes a track's sound. This page is about the eight that are MAGPIE's own: what each one is good at, and what its knobs do.

**To pick one:** go to SOUND with SAMPLE, the top left button. Press B3, the right button above the screen. Turn the ENCODER, the large dial to the right of the pads, and push it.

**To get to its settings:** B1 and B2, the other two buttons above the screen, go back and on a page. K1, K2 and K3, the knobs under the screen, turn the top row, and with SHIFT held they turn the bottom row. The tables here follow that order.

| Instrument | What it is | Good for |
| --- | --- | --- |
| [**STRIKE**](#strike-drum-synth) | Eight drums | Kits, and drums that glitch one at a time |
| [**LATTICE**](#lattice-microtonal-synth) | Four kinds of synth, in many tunings | Bells, soft pads, piano, plucks |
| [**WAVETABLE**](#wavetable-animated-wavetable-synth) | Two waves that change shape as they play | Sounds that keep moving |
| [**SWARM**](#swarm-detuned-wavetable-stack) | Up to 16 copies of a wave, slightly out of tune | Big, thick, noisy stacks |
| [**SLICER**](#slicer-the-plain-one) | A sample cut at its hits, a piece on each pad | Playing a break your own way |
| [**SHUFFLE**](#shuffle-the-loop-rearranged) | A loop that rearranges itself and stays in time | Breaks that never repeat, or do |
| [**MOSAIC**](#mosaic-sorted-by-ear) | The pieces of a sample, sorted by how they sound | Textures out of any recording |
| [**CRUMBS**](#crumbs-grains) | A piece of a sample, played as a stream of tiny grains | Slowing, freezing and smearing a hit |

They all go through the track's effects. Each has 20 to 32 presets, and SHIFT and B3 lists them. If none is the instrument you want, you can [write one](13-modules.md).

## APX

APX is one knob that takes a sound from clean to broken. It's on all four of the synths, in a different place on each, and every drum on STRIKE has its own.

As you turn it up, three things come in, one after another:

| APX | What comes in | What you hear |
| --- | --- | --- |
| 0 to 50 | **TONE** | Every key is a little out of tune, and a little brighter or darker, in its own way |
| 50 to 75 | **SLIPS** | Now and then a moment of the note repeats |
| 75 to 100 | **GLITCH** | Quick repeats, pieces backwards, half speed, dropouts |

**TONE is random once, then stays put.** Middle C might always be 25 cents flat and a bit dark, and the D above it always 8 cents sharp. It's the same today and next week, so you can learn it and write for it, like an old piano. At 50 a key can be up to 70 cents out, and a drum up to 175.

**The glitches are new every note.** On the synths, HOLD makes each key keep its own. HOLD is a pad on PERFORM: top row, third from the left.

**They're safe for your ears.** Sudden, harsh sounds can hurt, so a glitch:

- only repeats the note you're playing, never louder, and each repeat is quieter
- is softened above 5 kHz, and faded at every edge
- is never shorter than 30 milliseconds, so it stays a stutter and doesn't become a buzz
- never touches the start of a note, so your timing survives

Those are tests as well, so they can't slip.

You can also lean into it. On a synth's [TOUCH](04-navigation.md#touch) page, set INTO to BREAK, and pressing harder breaks up that one note.

## STRIKE: drum synth

Eight drums, each with its own sound, tuning, decay and APX. Any of them can be [a sample](#your-own-samples) or [a file you wrote](21-tutorial-drum.md) instead.

### The drums

A MODEL is a different way of making the same drum.

| Pad | Drum | Models |
| --- | --- | --- |
| 1 | Kick (BD) | ANALOG, FM, 808, SUB |
| 2 | Snare (SD) | NOISE, MODAL, 909, BRUSH |
| 3 | Tom | MODAL, FM, CONGA |
| 4 | Rim shot | CLICK, WOOD, CLAVE |
| 5 | Closed hat (HH C) | METAL, NOISE, FM |
| 6 | Open hat (HH O) | METAL, NOISE, FM |
| 7 | Clap | BURST, ROOM, SNAP |
| 8 | Percussion | ZAP, COWBEL (cowbell), BELL, GLITCH |

**Hit a drum and the knobs are that drum's.** They stay on it until you hit another, even while a pattern plays. Without the pads, K1 on the first page picks it.

### Pages

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | DRUM | MODEL | TUNE | DECAY | LEVEL | **APX** |
| 2 | TONE | SNAP | ACCENT | **APX ALL** | SWING | RATCHET |
| 3 | CHOKE | DRIVE | COMP | KIT LVL | | |

**TONE and SNAP** suit the drum. On a kick, TONE is how far the pitch falls and SNAP is the click at the front. On hats, TONE is how bright the metal is, and SNAP is how sharp the start is.

**CHOKE** lets one drum cut another off, the way closing a hat stops an open one. **RATCHET** repeats a hit quickly. **APX ALL** pushes every drum's APX up or down together.

### Your own samples

Any of the eight drums can be a sample instead. Hit the drum. Press **SAMPLE SELECT**, on the right side just above the ENCODER. Turn to a file, and push. While the list is open, the pads pick which drum it's for, so you can fill a kit without leaving.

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

RECALL works here too: SHIFT and SAMPLE RECORD (right side, just above STOP) puts the last thing the input heard onto the drum you hit last. To get a whole kit out of one loop, see [Tape to kit](04-navigation.md#tape-to-kit).

### Playing it

- **On the pads,** the bottom two rows are the eight drums, and the top two rows are the same eight, hit harder. Holding one does what [a hand or stick would do](04-navigation.md#touch).
- **In STEPS,** you write the drum you hit last. To change drum without leaving, hold SAMPLE and hit another.
- **From a keyboard,** notes 36 to 43 are the drums, and 44 to 51 are the harder ones.

## LATTICE: microtonal synth

Four synths in one, that can play in tunings a piano can't. It plays up to eight notes at once.

### Models

Three knobs shape all four: TIMBRE, COLOR and MORPH. What they do depends on the MODEL, which is K1 on the first page.

| Model | TIMBRE | COLOR | MORPH | Good for |
| --- | --- | --- | --- | --- |
| **FM** (one wave bending another) | How far apart the two are | How much it bends | Grit | Bells, glass, bass, electric pianos |
| **SOFT** | The wave's shape | How bright | How wide and thick | Pads, strings, washes |
| **KEYS** | How hard the hammer is | From metal to string | The noise of the key coming up | Piano, EP, toy piano |
| **PLUCK** | From breath to pick | How quickly it dies | How big the body is | Guitar, harp, kalimba, koto |

Each model remembers its own settings, so you can go between them.

**DRIFT** lets the pitch wander slowly, note by note. A little sounds like old hardware, and a lot makes SOFT seasick in a good way. **DETUNE** spreads the copies of a note apart.

### Pages

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | MODEL | TIMBRE | COLOR | MORPH | **APX** | TUNING |
| 2 | ROOT | DRIFT | DETUNE | GLIDE | VOICES | LEVEL |
| ENVELOPE | ENVELOPE | ATTACK | DECAY | SUSTAIN | RELEASE | VELOCITY |

### Tuning tables

A tuning is where the notes are. A piano splits each octave into twelve equal steps, and most music uses that. There are others, and they can sound sweeter, stranger, or like somewhere else. TUNING, on the first page, picks one.

| Tuning | What it is |
| --- | --- |
| 12-TET | The piano's twelve equal steps |
| JUST 5-LIMIT | Chords with no beating in them, in one key |
| PYTHAGOREAN | Pure fifths. Thirds are bright and tense |
| 19-EDO, 22-EDO, 24-EDO, 31-EDO | The octave in that many equal steps. 24 is quarter-tones |
| BOHLEN-PIERCE | 13 steps over a 3:1 "tritave", with no octaves at all |
| PELOG, SLENDRO | Gamelan scales |
| HARMONIC 16 | The first 16 notes of the harmonic series, like a natural horn |
| USER .SCL | Any Scala file loaded from the microSD card |

The screen shows each table's short name (JI-5, PYTHAG, BP-13, SLNDRO, HARM16, USER) so it fits. All of MAGPIE's synths share them.

**Your own tunings.** Put Scala files (`.scl`) in `MAGPIE/tunings` on the card and pick one with MENU → YOUR TUNINGS. It becomes USER on every synth, and the track you're on switches to it. There are thousands of them [in the Scala archive](https://www.huygens-fokker.org/scala/downloads.html). There's one USER tuning at a time, and a project keeps a copy of the one it uses, so it sounds the same on another card.

### Playing it

- **On the pads,** pad 1, bottom left, is the root, and each pad after it is the next note of the tuning. Every root is brighter, so you can find home in any of them. For a scale, press [16 LEVELS](04-navigation.md#pad-modes) (right side, second row, right button).
- **In STEPS,** a step gets the note or chord you played last.
- **To leave a note ringing,** press PAD FX and use HOLD: top row of pads, third from the left.
- **From a keyboard,** each key is the next note of the tuning, so an ordinary one plays 19-EDO with nothing to set up.

## WAVETABLE: animated wavetable synth

A wavetable is a row of waves, each a little different from the last. Playing one wave is a steady tone. Moving along the row makes the tone change, and that's the whole idea.

This synth has two of them, A and B. TABLE picks the row, POS is how far along it you are, and BLEND goes from A to B. ANIMATE moves POS for you, at A.RATE. It plays up to eight notes at once, in any of [LATTICE's tunings](#tuning-tables).

### Pages

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | TABLE A | POS A | TABLE B | POS B | BLEND | ANIMATE |
| 2 | A.RATE | **APX** | TUNING | ROOT | DETUNE | OCTAVE |
| ENVELOPE | ENVELOPE | ATTACK | DECAY | SUSTAIN | RELEASE | LEVEL |

### Tables and animations

- **Tables:** GLASS, VOCAL, PULSE, FORMNT (formant), BELL, METAL, ORGAN, NOISE, and USER, which is your own.
- **Your own wavetables:** put `.wav` files in `MAGPIE/wavetables` and pick one with MENU → YOUR WAVETABLES. The file is single waves end to end, 2048 samples each, which is what most synths export; one short wave on its own works too. POS moves through them. They're trimmed to the harmonics the table can play cleanly, and the project keeps its own copy.
- **Animations**, twelve ways to move along the table: SCAN, BOUNCE, STEP, DRIFT, SPIRAL, RANDOM, WOBBLE, SWEEP, RISE, FALL, PULSE, CHAOS.

The pads, steps and HOLD work as they do on [LATTICE](#lattice-microtonal-synth).

## SWARM: detuned wavetable stack

One wave with a crowd of copies round it, each slightly out of tune. Our ears hear that as one huge sound.

- **SWARM** is how many copies, from 1 to 16. **DETUNE** is how far out of tune they are.
- **BLEND** goes from the one in the middle to the crowd.
- **NOISE** adds breath underneath.
- **ANIMATE** and **A.RATE** keep the wave moving, as on WAVETABLE.
- **PHASE M** lets the main wave push the others about, for an edge without a filter.
- **RETRIG** starts every copy together on each note. Off, they run free, and that's where most of the movement comes from.

### Pages

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | TABLE | POS | ANIMATE | A.RATE | SWARM | DETUNE |
| 2 | NOISE | **APX** | TUNING | ROOT | OCTAVE | BLEND |
| 3 | PHASE M | RETRIG |  |  |  |  |
| ENVELOPE | ENVELOPE | ATTACK | DECAY | SUSTAIN | RELEASE | LEVEL |

The pads, steps and HOLD work as they do on [LATTICE](#lattice-microtonal-synth). Try it in JUST 5-LIMIT: the copies beat against each other much more slowly, and it sounds like a different synth.

## SLICER, SHUFFLE, MOSAIC and CRUMBS

Four ways to cut a sample up. They all start with a built-in drum loop, so there's something to play straight away. SAMPLE SELECT loads one of yours, and it stays when you change from one of them to another.

**You can cut up your own playing.** Play a beat, press LOOP twice (right side, second row, left button) to put it on the track's tape, then pick one of these. The loop goes straight in. SHIFT and − puts it back.

Each has about 20 [presets](04-navigation.md#sound--sample). They change how a sample is cut and played, never which sample, so try them all on yours.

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

**MENU → SLICES TO STEPS** writes the loop as steps: a piece each, where it was hit, with its timing. PLAY sounds like the loop, but now the tempo is yours and every piece can be moved, swapped or taken out. Slower than the original there are gaps between the pieces, and that's what FILL is for. SHIFT and − undoes it.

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
