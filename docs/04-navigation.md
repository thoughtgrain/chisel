# 04 · Navigation

This is every screen, what it's for and what the controls do there. You don't need to read it in order. If MAGPIE is new to you, [Getting started](00-getting-started.md) is the friendlier way in, and this is where you come afterwards to look something up.

Each section starts with how to get to the screen and where that button is. For the whole panel in words, there's [Where everything is](12-the-panel.md).

## The idea

**A button does what's printed on it. With SHIFT held, it does what's printed under it.** SHIFT is on the left side, just above the slider. If you know Akai's own software, you already know where most things are.

Every screen works the same way:

- **K1, K2 and K3**, the knobs under the screen, turn the top row of settings. **With SHIFT held, they turn the bottom row.**
- **B1, B2 and B3**, the buttons above the screen, do what's written right under them.
- **The ENCODER**, the large dial on the right, moves through whatever the screen is a list of. Push it to choose.
- **PAD BANK**, on the right of SHIFT, goes to the next track.
- **SAMPLE**, the top left button, always takes you home to SOUND.

| To | Press | Where it is |
| --- | --- | --- |
| Shape the sound | [SAMPLE](#sound--sample) | Left side, top row, left button |
| Write steps, or go to scenes | [SEQ](#steps--seq), once or [twice](#scenes--seq-seq) | Left side, top row, right button |
| Play effects with the pads | [PAD FX](#perform--pad-fx) | Left side, second row, left button |
| Put effects on the track | [KNOB FX](#effects--knob-fx) | Left side, second row, right button |
| Mix | [MUTE](#mix--mute) | Right side, top row, right button |
| Load a file from the card | [SAMPLE SELECT](#browse--sample-select) | Right side, just above the ENCODER, left button |
| Record sound, or use tape | [SAMPLE RECORD](#record-and-tape--sample-record) | Right side, just above STOP |
| Find anything else by name | [The MENU](#help-and-the-menu) | Hold SHIFT and push the ENCODER |

### From an idea to a track

The screens follow the order you'd work in, and what you were doing comes with you:

1. **Pick a sound.** SAMPLE, then B3. The pads play it.
2. **Shape it** with the knobs. B1 and B2 have more pages.
3. **Write it down.** SEQ turns the pads into steps, and the knobs still do what they just did.
4. **Change one step.** Hold it and turn a knob.
5. **Add effects** with KNOB FX. SEQ from there writes that effect, step by step.
6. **Keep it as sound.** SAMPLE RECORD, then B3, presses the track to tape and frees the synth.

## The rules

These hold on every screen, so once you know them, a new screen has few surprises.

1. **The printed name wins.** If a button says STEP EDIT under it, SHIFT and that button is STEP EDIT.
2. **PAD BANK picks the track.** Hold it and turn the ENCODER to go straight to one, or tap pad 1, 2, 3 or 4 along the bottom.
3. **Six settings to a page.** The row the knobs are on is the highlighted one. On a sound's first page, LEVEL is always SHIFT and K2, and APX is beside it on SHIFT and K3.
4. **You never need the pads to get around.** Everything they do, the ENCODER, its push and the three buttons above the screen can do too. That's for anyone who finds the pads hard to use, and it leaves the door open to other hardware.
5. **Pads and knobs never take you to another screen.** Only buttons do. The exception is an empty track, where a pad opens the list of sounds, and the screen says so.
6. **Nothing jumps.** A setting moves from where it is, however the knob happens to be sitting ([Knob takeover](#knob-takeover)).
7. **An accident does nothing.** Buttons that go somewhere act when you let go, and not if you were turning a knob. If MAGPIE ignores something, it says so. [How it tells](22-under-the-hood.md#telling-a-hand-from-an-accident) is worth a read if you're curious.
8. **Red is only for recording.** It always comes with the word REC too.

### Knob takeover

A real knob can't move by itself. So when you change page, the knob is pointing one way and the setting on the screen is somewhere else. There are three ways to deal with that, and you pick one in [MIDI CONFIG](#settings-pages), for the knobs and for the fader:

| | What happens when you turn |
| --- | --- |
| **SCALED** | The setting starts moving straight away, towards the knob, and the two meet by the end of the turn. The knobs start on this |
| **CATCH** | Nothing, until the knob passes the setting. Then they move together. The fader starts on this |
| **INSTANT** | The setting jumps to the knob |

I started the knobs on CATCH, and it made them feel dead: every press of SHIFT meant hunting for the setting again. SCALED always does something. The fader is different, because it's mostly a volume, and a volume should follow your finger.

Until they meet, a hollow marker on the setting's bar shows where the knob really is. On CATCH the screen also says which way to go, like `K1 · TURN DOWN TO CATCH`.

### The fader

The fader is the slider on the left side, under SHIFT. It has one job on every screen, and you choose it with **SHIFT and pad 9** (left column, second row from the top): the track's level, a crossfade between scenes, a macro, APX, or the main level. In a list of files or projects, it scrolls.

## HELP and the MENU

**To get here:** hold SHIFT and push the ENCODER.

The **MENU** has everything SHIFT can do, by name, with the shortcut beside it. You can work this way all the time. Nothing in it needs two hands after the first press.

The first line is **HELP**. While it's on, nothing you touch changes your sound. Instead, the screen says what that control does on the screen you came from, and draws the panel with that control filled in. SHIFT and a push of the ENCODER leaves.

## Screens

### SOUND · SAMPLE

**To get here:** press SAMPLE, the top left button. Press it again for the sound's first page.

This is home. The pads play the track, and the knobs shape its sound, six settings to a page. B1 is the page before, B2 the page after, and **B3 is the list of sounds**. An empty track says **+ ADD A SOUND**: push the ENCODER, or tap any pad.

**Finding a sound.** The list starts with what a sound is for: YOURS, KITS, BASSES, LEADS, PADS, KEYS, PLUCKS, MALLETS, BREAKS and TEXTURES. You usually know you want a bass long before you know what should make it. Turn to hear each one, push to keep it, and B1 goes back to what you had. Under those are the **engines**, the machines that make the sounds.

**Presets.** SHIFT and B3 lists only the sounds for the engine you're on, about thirty each, then yours. SAVE THIS SOUND, the first line, writes a small text file to `MAGPIE/presets/`. Your tuning stays as it is while you listen through, unless a preset is about its tuning.

**What the pads play** depends on the engine:

| Engine | The pads |
| --- | --- |
| STRIKE | Eight drums on the bottom two rows, and the same eight hit harder on the top two. The knobs change the one you hit last |
| LATTICE, WAVETABLE, SWARM | Notes, lowest at the bottom left |
| SAMPLER | The sample at different pitches, or in slices with CHOP |
| STRETCH | Slices, with CHOP |
| SLICER, SHUFFLE, MOSAIC, CRUMBS | [The sample, in pieces](08-instruments.md#slicer-shuffle-mosaic-and-crumbs) |
| STREAM, LOOPER | Sixteen places in the loop to jump to |

**On anything with a sample:** pushing the ENCODER zooms the picture, and LOOP, on the right side, turns looping on and off. SHIFT and LOOP plays it backwards.

**Your own tunings and wavetables** load from the MENU ([how](08-instruments.md#tuning-tables)).

#### The last pages

The last pages of every synth are the same ones, in the same order. So you can count your way to them with **B1**, the left button above the screen, from the first page:

| Presses of B1 | Page | What it's for |
| --- | --- | --- |
| 1 | [TOUCH](#touch) | What happens to a note while you hold it or press harder |
| 2 | [2ND](#2nd-a-second-sound-that-comes-in) | A second sound that comes in when you hold |
| 3 | [LEAN](#lean) | What your finger does to the effects |
| 4 | [ENVELOPE](#envelope) | How a note starts, fades and ends |
| 5 | [EQ](#eq) | Tone: lows, mids and highs |

STRIKE has no 2ND or ENVELOPE, because each of its drums has a decay of its own. SAMPLER, and synths made from files, have no TOUCH, so their pages are one press closer. The MENU opens each by name.

#### TOUCH

Most instruments care about one thing: how hard you hit. A real one goes on listening. A finger can lean on a string, and a hand can stop a bell. TOUCH is that second half. [Watch and hear it](00-getting-started.md#6-hold-a-note-and-lean-on-it).

| | K1 | K2 | K3 |
| --- | --- | --- | --- |
| | INTO | HOLD | TIME (STRIKE: RATE) |
| SHIFT | HIT | PRESS | TAIL (STRIKE: AFTER) |

- **INTO** is what the note turns into.
- **HOLD** is how far it gets there just by being held, over **TIME**. **PRESS** is how far it gets by pressing harder, straight away. Use either, or both.
- **HIT** is how much a harder hit is brighter and snappier, not only louder.
- **TAIL** makes a tap stop short and a long hold ring on.

| INTO | Where the note goes |
| --- | --- |
| PAD | Two warm voices rise out of it, one to each side |
| BRIGHT, DARK | The tone opens or closes |
| GROWL | It gets rougher |
| SWELL | It starts quiet and grows |
| VIBRTO | It starts to shake |
| OCTAVE | The octave above fades in |
| BREAK | It breaks up, through APX |

**On drums, each one has its own.** NATURL does what a player's hand or stick would do:

| Drum | When you hold it |
| --- | --- |
| Kick (BD) | The beater stays on the head: shorter and drier |
| Snare (SD) | A press roll that dies away, and swells if you lean. With brushes, they stir |
| TOM | A hand leans on the head: shorter, and higher the harder it leans |
| RIM | The stick bounces, softer each time |
| Hats | A foot or hand closes them |
| CLAP | More hands join in |
| PERC | Cowbell and bell are damped, ZAP repeats, GLITCH sticks |

Any drum can have DAMP, ROLL, BOUNCE, STIR, BEND or FREEZE instead. RATE is how fast the strokes come, and AFTER is how long still counts as a tap.

**In a pattern**, a step is a tap unless its LENGTH is longer than one. Then it's held, so you can write rolls and damped hits as well as play them. Pressing is recorded too.

The picture shows all this as it happens: a dim curve for a tap, a bright one for a hold, and a marker for the note under your finger.

#### 2ND: a second sound that comes in

TOUCH changes the note under your finger. 2ND leaves that note as it is, and brings another one in beside it if you stay. A tap never does. So a kalimba stays a kalimba, and a pad arrives under only the notes you hold.

| | K1 | K2 | K3 |
| --- | --- | --- | --- |
| | 2ND | BY | AFTER |
| SHIFT | LEVEL | FIRST | GLITCH |

- **2ND** is what comes in: PAD, GLITCH, GLASS, DRONE, SAMPLE, or OFF.
- **BY** is what brings it in: HOLD, LEAN or EITHER. If it's leaning, pressing harder makes it louder.
- **AFTER** is how long you have to hold, from 0.15 to 3 seconds.
- **FIRST** is how much of the first sound stays.
- **GLITCH** roughs up the second sound, like APX does the first.

The second sound is a whole engine of its own, sitting in the second place of the track's [EFFECTS](#effects--knob-fx). Go there to change it as much as you like. It doesn't use up one of your four effects. To use your own sample, press SAMPLE SELECT while you're on this page.

#### LEAN

LEAN ties your finger to the track's effects.

| | K1 | K2 | K3 |
| --- | --- | --- | --- |
| | FILTER | ECHO | REVERB |
| SHIFT | DRIVE | GRAINS | TO the next track |

They all start in the middle, doing nothing. **Turn one right**, and it's only there while you lean: the filter opens, or the note goes into the echo. **Turn it left**, and it's there already and leaning takes it away. An echo you've leaned into keeps going after you let go.

**Your finger can move any other setting too.** It's the fifth modulator, also called LEAN. Hold B2 on EFFECTS or MIX, turn the ENCODER to LEAN, then turn the knob it should move. If pressing hard isn't for you, set **BY** to HOLD, and it works from how long the pad is down instead.

#### ENVELOPE

An envelope is the shape of a note over time: how quickly it starts, whether it settles or fades, and what happens when you let go.

| | K1 | K2 | K3 |
| --- | --- | --- | --- |
| | ENVELOPE | ATTACK | DECAY |
| SHIFT | SUSTAIN | RELEASE | VELOCITY, LEVEL or CURVE |

ENVELOPE picks the kind. A setting that kind doesn't use shows a dash.

| Kind | What it does |
| --- | --- |
| ADSR | Rises, settles, stays there while you hold, then fades. The usual one |
| ASR | Rises and stays full while you hold. Good for organs |
| SWELL | ADSR with a slow start, like a bow |
| LOOP | Rises and falls again and again while you hold |
| PLUCK | Dies away, held or not |
| DRUM | A moment of punch, then a drop. Letting go changes nothing |
| BELL | A strike, with a longer ring underneath. SUSTAIN is how much ring |
| 1 SHOT | A tap plays the whole shape |

**Your sound is drawn behind the line.** Bright is what the envelope lets through, and faint is what it takes away. On SAMPLER that's your sample in real time, so you can see which hit a short decay cuts off.

#### EQ

An EQ turns different parts of a sound up or down.

| | K1 | K2 | K3 |
| --- | --- | --- | --- |
| | EQ LOW | EQ MID | EQ HIGH |
| SHIFT | LOW CUT | MID HZ | HIGH CUT |

LOW is below about 120 Hz, where a kick lives, and HIGH is above 5 kHz, where hats do. MID HZ moves the middle one to where you need it. The cuts take away everything below or above a point.

**On STRIKE each drum has its own.** Hit another drum, and the page is that one's. This EQ is part of the sound, so it's saved in presets and goes onto the tape. If you want one after the drive instead, there are EQ effects as well.

#### Pad modes

These three buttons light up and change what the pads play. Press the lit one again to go back.

**16 LEVELS** (right side, second row, right button) makes the pads a scale. The knobs are ROOT, SCALE and OCTAVE, with velocity, level and APX under SHIFT. **SHIFT and B3** gives every synth this root and scale. **SHIFT and 16 LEVELS** changes what the sixteen pads are: a scale, sixteen strengths of the last note, or sixteen pitches around it. On LOOPER and STREAM, the pads change the speed or level of the loop that's playing.

**CHOP** (right side, top row, left button) cuts a sample into 4, 8 or 16 slices, one to a pad. B1 to B3 pick how many. SHIFT and CHOP chooses whether a slice stops when you let go.

**NOTE REPEAT** (left side, bottom row, right button) is the **arp**, below. Press it to leave it on, or hold it to have it only while you hold.

#### The arp

An arp takes the notes you're holding and plays them one after another, in time.

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | MODE | RATE | OCTAVES | LATCH | GATE | CHORD |
| 2 | REPEAT | HUMAN | HITS | STEPS | ROTATE | MUTATE |
| 3 | PROB | RANDOM | JUMP | LOOP | | |

- **Page 1** is the order, the speed and how many octaves. LATCH keeps going after you let go.
- **Page 2** makes a rhythm of it: so many HITS, spread evenly over so many STEPS, turned round by ROTATE. MUTATE lets it wander.
- **Page 3** is chance. LOOP brings the same chances round again, so a phrase you like comes back.

On drums it plays everything you hold on every sixteenth, which is a roll. B1 and B2 make it slower or faster, and B3 swaps between straight and triplet. It works on notes from a pattern or from MIDI too.

### Scales

There are 22: CHROMATIC, MAJOR, MINOR, DORIAN, PHRYGIAN, **LYDIAN**, MIXOLYDIAN, LOCRIAN, HARMONIC MINOR, MELODIC MINOR, LYDIAN DOMINANT, LYDIAN AUGMENTED, PHRYGIAN DOMINANT, DOUBLE HARMONIC, HUNGARIAN MINOR, MAJOR and MINOR PENTATONIC, BLUES, HIRAJOSHI, IN SEN, WHOLE TONE and DIMINISHED.

Turn K2 on 16 LEVELS, and the screen says what's in each one. LYDIAN is `1 2 3 #4 5 6 7`.

A scale belongs to the track. The pads play it, a step's NOTE stops only on its notes, and GEN stays inside it. In a tuning with more than twelve notes, you get the nearest notes that tuning has. PELOG, SLENDRO and BOHLEN-PIERCE are scales already, so they play as they are.

### EFFECTS · KNOB FX

**To get here:** press KNOB FX, on the left side: second row, right button.

This is the track's **chain**. Sound goes through it left to right: the engine first, then up to four effects. It's drawn along the top of the screen. A filled square is on, a hollow one is off, and the highlighted one is yours to change. The pads keep playing, so you hear what you turn.

| To | With the ENCODER | Or hold KNOB FX and use the pads |
| --- | --- | --- |
| Pick an effect | Turn | Tap its pad. Pad 1 is the engine |
| Swap it for another | Push | |
| Add one | Turn past the end to **+ ADD** and push | Tap the pad after the last one |
| Move one | Hold the push and turn | Hold its pad, tap another |
| Remove one | Hold ERASE and push | Hold ERASE and tap its pad |
| Switch it off or on | B3 | |

ERASE is the button in the bottom left corner. B1 turns the effect's page.

**Presets.** SHIFT and B3 lists five to ten for the effect you're on. Turn to hear them, push to keep one, B1 to go back.

**Chains.** B1 on + ADD lists whole chains that already work together: DUB, SHIMMER, CLOUDS, TAPE, PUNCH and more. They replace what's there, and SHIFT and − brings that back. **SAVE THIS CHAIN**, the first line, keeps yours for any track and any project. It's a small text file, `MAGPIE/presets/NAME.chain`, so you can give it to someone else.

**Why four?** Each effect costs processing power, and all four tracks share it. Three always felt one shy of enough, because there was never room for a reverb on the end. New tracks start with none. If you'd like some waiting for you, **NEW TRACKS** on the [METRONOME](#settings-pages) page does that. The list greys out anything that won't fit.

You can write your own effects too ([how](15-tutorial-effect.md)). They're in the same list, marked FILE.

#### Modulators

A modulator turns a knob for you, over and over. Each track has four, named by shape: △, □, ⬡ and ○.

**To tie one to a setting:** hold B2, the middle button above the screen, and turn the knob you want it to move. How far you turn is how far it goes. If holding is hard, SHIFT and B2 leaves it on, and B2 ends it. [Watch it done](00-getting-started.md#9-make-something-move-by-itself).

**From SOUND**, it's SHIFT and B2, and then the knobs choose settings of the sound itself.

**To change how it moves:** tap B2. TYPE is the kind:

- **WAVE** goes up and down.
- **RANDOM** goes somewhere new each time.
- **FOLLOW** listens to how loud the track is.
- **ADSR** is a shape that starts with each note.
- **SEQ** has steps of its own, and can be a different length from your pattern, so the two drift.

RATE, AMOUNT, SHAPE and GLIDE do the rest. B1 unties it, and B3 chooses whether it moves both ways or only up. A setting that's being moved wears the modulator's shape beside its name.

### PERFORM · PAD FX

**To get here:** press PAD FX, on the left side: second row, left button.

Here the pads are effects you play. Lean on one and it comes in, harder for more, and let go and it finishes by itself. Pads 1 to 12, the bottom three rows, are effects. The top row is things the sound can do, like RETRIG, FREEZE and REVERSE.

They work whether or not the effect is on the track, and nothing is added to your chain. A dark pad means there isn't the processing power for it right now.

- **B3, SETS**, changes all twelve: CLASSIC, DUB, GLITCH, LO-FI or SPACE. K3 is how far a pad goes.
- **B1, LATCH**, keeps a pad on without holding it. SHIFT and B3 lets them all go.
- **B2, TEMP**, is a safety net. Tap it, change anything you like, and tap it again to go back.
- **Without the pads**, the ENCODER picks one, and the fader or the knobs play it.

**SHIFT and PAD FX is FLEX BEAT**: stutters and stops for the whole mix, for as long as you hold a pad.

| Pad | What it does |
| --- | --- |
| 1 to 4, the bottom row | Repeats: quarter, eighth, sixteenth, thirty-second |
| 5 | Backwards |
| 6 | Half speed |
| 7 | Tape stop |
| 8 | Gate |

Or turn the ENCODER to one, and push to switch it on and off.

### SCENES · SEQ, SEQ

**To get here:** press SEQ twice. It's on the left side: top row, right button.

A scene is a section of a song, like a verse or a chorus. It keeps every track's sound, effects, mix, steps and tape. **You're always in one, and what you change belongs to it.** There are 128, sixteen to a bank, and PAD BANK goes through the banks. [Watch two scenes become a song](00-getting-started.md#14-make-a-second-section).

| To | With the ENCODER | With the pads |
| --- | --- | --- |
| Start a new scene, as a copy of this one | Turn to an empty place, push | Tap an empty pad |
| Go to a scene | Turn to it, push | Tap it |
| Clear one | Hold ERASE and push | Hold ERASE and tap it |
| Undo what you changed in this one | Push on it, and again to agree | Tap it, and again to agree |

A scene waits for the next bar before it starts, and B2 changes that to the next beat or straight away. B3 goes to one at random. The knobs are the track's LENGTH, SPEED and SWING, and the tempo.

Going back to how a scene was only touches its sound and mix. Your steps stay. It asks first, because it's a bad surprise if you didn't mean it.

**From any other screen**, hold SEQ and tap a pad or turn, then let go. You go to that scene, and stay on the screen you were on.

**One sound all the way through a song:** SHIFT and B2, SOUND TO ALL, copies this track's sound and effects into every scene. SHIFT and − takes it back.

**Moving slowly from one to the next:** set [the fader](#the-fader) to SCENE MORPH, and it crossfades every setting between the scene you're in and the one that's waiting.

Echoes and reverbs ring on over the change, so a new section doesn't cut the last one off.

#### SONG

**B1** puts scenes in order. Tap them one after another, or turn to a part and set it with the knobs: K1 is how many bars, K2 which scene. PLAY starts from the top and stops at the end. A push of the ENCODER plays from the part you're on.

**B2, LOOP PART,** goes round one part, so you can work on a chorus without sitting through the verse. While the song plays, the corner of every screen says how much is left.

### STEPS · SEQ

**To get here:** press SEQ, on the left side: top row, right button. Press it again for SCENES.

A bar is cut into sixteen steps, and each pad is one of them. Pad 1, bottom left, is the first, and pad 16, top right, is the last. A pattern can be up to 128 steps, which is eight bars. Each track has its own length, so a short one can go round against a long one.

STREAM and LOOPER have no steps, because they're always playing.

**What the lights mean.** Shape and words on the screen say the same thing, so you don't have to rely on the color.

| Pad | The step |
| --- | --- |
| Dark | Is empty |
| The track's color, bright | Plays |
| The track's color, dim | Is in the middle of a longer note |
| White, dim | Has another drum on it, or only changes a setting |
| White, bright | Is playing now, or is the one you're holding |

#### Writing steps

**One at a time.** Tap a pad, or turn the ENCODER to a step and push. It gets the note or chord you played last, and the bottom of the screen says which. Do it again to take it away. To choose another note without leaving, hold SAMPLE, and the pads are your instrument until you let go.

**A long note.** Hold the step where it starts, and tap the one where it ends.

**Chord after chord.** With the song stopped, press SEQ RECORD (right side, just above PLAY). Play a chord, let go, and it moves to the next step. Turn the ENCODER while you hold a chord to make it longer, or with nothing held to leave a gap. Press SEQ RECORD again when you're done.

**Playing it in.** Press SEQ RECORD, then PLAY. Your notes go in, and so does how hard you lean and every knob you turn. Drums go round, so you can add a hit each time. Other sounds run on until you stop, up to eight bars. **REC LENGTH** on the [METRONOME](#settings-pages) page changes that.

**After the fact.** MAGPIE remembers what you play while the song runs, recording or not. Hold SEQ and press LOOP (right side, second row, left button), and it becomes steps. LOOP lights when there's something to keep. It's forgotten when you change track, sound or scene, or after half a minute without playing.

**If the timing's off:** SHIFT and pad 14 (top row, second from the left) puts every note on its step. SHIFT and pad 10, just below it, decides whether recording does that for you.

**To take something back,** SHIFT and − undoes it. The − is under the ENCODER, on the left.

#### More than sixteen

**− and +**, under the ENCODER, go sixteen steps back or on. On the last ones, + asks if you'd like sixteen more, and + again adds them. While the song plays, the pads follow it. Touch a step or a knob and they wait for you, then follow again after four seconds. **STEPS FOLLOW** on the METRONOME page changes that.

#### Making one step different

**Hold a step and turn a knob.** Only that step changes, and its setting gets a star. With the song stopped you hear the step while you hold it. Turn the ENCODER, still holding, to get to its effects. A step can have up to eight settings of its own. Hold ERASE and turn a knob to put one back. [Watch it done](00-getting-started.md#12-write-a-pattern).

**If holding is hard:** SHIFT and SEQ is **STEP EDIT**. It's the same screen with a step held for you. Pick one with a pad or the ENCODER, and turn.

#### The three tabs

The buttons above the screen are tabs, and the lit one is where you are. Press it again for its next page.

| Tab | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| **NOTE** (B1) | NOTE (STRIKE: DRUM) | VEL | LENGTH | CHANCE | COND | NUDGE |
| its second page | RATCHET | CHORD | ACCENT | STEPS | SPEED | SWING |
| its third, PRESSURE | PRESS | SHAPE | LENGTH | | | |
| **SOUND** (B2) | The sound's own settings, or an effect's | | | | | |
| **VALUES** (B3) | Which setting | This step's | The rest's | | | |

**NOTE** is what the step plays:

- **VEL** is how hard it's hit. **LENGTH** is how long it lasts.
- **CHANCE** is how often it plays at all. **COND** plays it only on some rounds, like the second of every four (2:4), or only during a fill.
- **NUDGE** moves it early or late. **RATCHET** repeats it quickly. **CHORD** stacks up to three more notes on it.
- **PRESSURE** is how it's leaned on while it lasts: how much, and in what shape. A drum step has to be longer than one for that, because a tap can't lean.

**VALUES** is one setting across all sixteen steps, drawn as bars. It's how you'd write a filter the way you write a tune. K1 picks the setting, K2 changes this step, and K3 changes all the steps that don't have a value of their own.

**There are four ways to make a setting move**, and they overlap:

| | Best for |
| --- | --- |
| Hold a step and turn | One or two steps that should be different |
| VALUES | Seeing and drawing the whole line |
| SEQ RECORD, PLAY, and turn | Playing it by hand |
| [A modulator](#modulators) | Movement that isn't tied to the steps |

**With SHIFT held**, B1 is FILL, B2 changes how many drums STRIKE shows, and B3 is GEN.

#### GEN

GEN writes patterns for you. Instead of placing steps, you set rules, and every step asks the rules what to play.

**To get here:** on STEPS, hold SHIFT and press B3. It starts off, so looking changes nothing. Turn any knob or press **B3, NEW**, and it starts. Press B3 again for a different one. SEQ goes back to your steps.

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | MODE | STEPS | PULSES | ROTATE | ROOT | CHORD |
| 2 | HARMONY | VOICING | STYLE | MELODY | PHRASE | RANGE |
| 3 | REPEATS | TIME | OFFSET | PACE | VELO | ACCENT |
| 4 | SUSTAIN | TIMING | CHANCE | RANDOM | MUTATE | LOOP |

- **Page 1 is the rhythm.** PULSES are spread as evenly as they'll go over STEPS, and ROTATE turns them round.
- **Page 2 is the notes.** HARMONY moves the chord through a progression, and the rest turn the chord into a line.
- **Page 3 is repeats and force.**
- **Page 4 is feel and chance.** LOOP repeats the lot every so often, so a happy accident comes back.

**On drums it writes a beat.** Each drum has the places it usually goes, and STYLE picks HOUSE, BEAT, BREAK, TRAP or LATIN. PULSES is called HOW BUSY.

**MODE is how GEN and your own steps mix:**

| MODE | What plays |
| --- | --- |
| OFF | Your steps only |
| JOIN | Both. Where they meet, yours wins |
| REPLACE | GEN only |
| AND | Your steps, but only where GEN has a pulse |
| XOR | Either one, never both together |
| MASK | Your steps, except where GEN has a pulse |

AND and MASK add nothing new. They use GEN's rhythm to thin yours out.

**To keep what it wrote, PRINT it.** On GEN, hold SHIFT and press B3. What you're hearing becomes ordinary steps, and GEN switches off. GEN changes from round to round and a print keeps one, so make the pattern longer first if you want more of it. [What a print keeps](22-under-the-hood.md#printing-gen) has the detail.

### MIX · MUTE

**To get here:** press MUTE, the right button of the top row on the right side.

There are four pages, and B1 and B2 go through them: TRACKS, MAIN, EQ and OTT.

**TRACKS** is the four tracks. The ENCODER picks one, and the knobs are its LEVEL, PAN and FILTER. With SHIFT they send it into the other tracks. **B3 mutes it**, and SHIFT and B3 plays it alone (solo). SHIFT and MUTE brings everything back.

The pads are quicker, if you like them: the bottom row mutes tracks 1 to 4, the second row solos them, and the third listens to the input through them.

**The other three are the whole mix together:**

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| MAIN | LEVEL | COMP | WARMTH | BASS | WIDTH | DSP (to read) |
| EQ | 100 HZ | 300 HZ | 1 KHZ | 3 KHZ | 10 KHZ | AMOUNT |
| OTT · LIMIT | OTT | TIME | COLOR | LIMIT | | |

- **COMP** holds the loud parts down, so the mix sits together. **WARMTH** is a little overdrive.
- **BASS** lifts the bottom. **WIDTH** is how wide it is, from mono at 0 to twice as wide at 200.
- **The EQ** has the mix itself behind it, in grey, so you can see what you're turning up.

**OTT** makes everything louder, closer and brighter. It splits the mix into lows, mids and highs, turns down what's loud in each, and turns up what's quiet. OTT is how much, TIME is how fast, and COLOR leans it to the lows or the highs. It's laid out like the Dirtywave M8's. A little goes a long way.

**LIMIT** is the last thing before the output, and it stops the sound breaking up when it's too loud. At 0 it leaves everything alone until the very top. At 100 it rounds everything a little, which is thick on drums and rough on chords. Projects from before v0.7.2 open at 100, because that's how they sounded. If their chords sound dirty, turn it down.

**B3, PRESETS,** has 18 starting points, from WARM and PUNCH to SMALL SPEAKER and RADIO. Turn to hear them over your song, push to keep one. They leave your levels alone, so you can compare. That idea came from the Polyend Play. Change one, and the first line of the list saves it as yours.

The mix belongs to the project, not to a scene, because it's the sound of the record. The order everything happens in is [here](22-under-the-hood.md#the-order-of-the-mix).

### RECORD and TAPE · SAMPLE RECORD

**To get here:** press SAMPLE RECORD, on the right side: just above STOP.

Every track has a **tape**: a loop that plays beside its sound. The idea is to keep something quickly and move on. Play or write a beat, press it to the tape, and it carries on while the engine is free for another layer, or another sound altogether. [Watch it done](00-getting-started.md#13-keep-what-you-just-played).

| Control | What it does |
| --- | --- |
| **B3, PRESS** (or LOOP, from SOUND) | Puts the last bars the track played onto the tape. Its steps come off the engine |
| Again | Adds another layer. To play one first, press SAMPLE to get back to the pads |
| **B2, LIFT** | Takes the last layer off, and gives you its steps back |
| **ERASE and B2** | Wipes the tape. B2 brings it back |
| **K2, BARS** | How much to take: AUTO, 1, 2, 4 or 8 |
| **K3, TAPE** | Its level |

You don't have to get ready for it. MAGPIE always keeps the last 32 seconds of every sound, so you can press late, in the middle of a bar, and the loop is still in time.

Your effects stay live on the tape. Like real tape, if you change the tempo, the pitch changes too. On SAMPLER and STRETCH the LOOP button loops the sample instead, so use B3 here for those.

#### Tape to kit

**SHIFT and B3** turns the loop on the tape into a drum kit that plays it. It works on anything you've pressed, and on a loop from the card.

![RECORD with a loop on the tape and SHIFT held: B3 says TO KIT](img/kit-tape.png)

[Listen: a loop, then the kit made from it with the kick down, the snare up, and a roll by leaning on its pad](audio/kit-played.mp3)

It listens for each hit, puts the ones that sound alike together, and gives each group to the drum it's most like. Then it writes the steps, with how hard each hit was. PLAY gives you the same loop, and now you can change it. SHIFT and − puts everything back.

It needs clear hits. For a loop with singing or chords all the way through, use the slices on SAMPLER, or the [slicers](08-instruments.md#slicer-shuffle-mosaic-and-crumbs).

#### Recording from outside

1. **Pick the track** with the ENCODER.
2. **Pick what to record** with K1: the input, another track, or the main mix. B1 lets you listen to the input.
3. **Push** to start, and push again to stop.

The track becomes a LOOPER for it. If it already has a sound, MAGPIE says so before it changes anything.

**Missed it?** MAGPIE always has the last 25 seconds of the input. **SHIFT and SAMPLE RECORD, RECALL,** puts them on the track and saves them to the card.

### BROWSE · SAMPLE SELECT

**To get here:** press SAMPLE SELECT, on the right side: just above the ENCODER, left button.

This is every WAV in `MAGPIE/samples/` on your card. Turn to move through them, and push to load one. PAD BANK changes which track it's for, without losing your place.

**B2 is where it goes:**

| B2 | |
| --- | --- |
| A drum | On STRIKE, the one you hit last. The pads pick another |
| TO: ENGINE | The track's sampler or looper |
| TO: TAPE | The track's tape, as a loop |
| TO: DISC | Played straight from the card, however long it is |

Any ordinary WAV works: 16, 24 or 32-bit, mono or stereo, any sample rate. **SHIFT and SAMPLE SELECT** saves the track's sample.

**Long recordings.** All your samples share 1 GB of memory, and the screen says how much is left. On STREAM, anything over a minute plays from the card instead, so an hour-long file is fine. It can't be reversed or recorded over like that. STREAM records straight to the card too, for as long as you like. LOOPER keeps its loop in memory, up to six minutes: **LENGTH** is in bars, or FREE, where you press REC once to start and again to close the loop. [How samples are kept](22-under-the-hood.md#samples-memory-and-the-card) explains the limits.

## ERASE

**Hold ERASE, in the bottom left corner, and use the thing that should go.** While you hold it, the screen says what that can be. SHIFT and − brings any of it back.

| ERASE and | Clears |
| --- | --- |
| PAD BANK, or SAMPLE | The whole track |
| SEQ | Its steps |
| KNOB FX | Its effects |
| MUTE | Its mix, back to normal |
| SAMPLE RECORD | Its tape |
| LOOP | What MAGPIE remembers of your playing |
| A pad on SOUND or EFFECTS | Every step that plays that drum or note |
| A pad in STEPS, or in SCENES | That step, or that scene |
| A knob | That setting, back to where it started |
| − in STEPS | The last 16 steps |

Changing a track's sound keeps its steps, because that's often what you want. To start the track again, choose EMPTY in the list of sounds.

## Settings pages

Each of these is a list. Turn the ENCODER to a line, and K1 changes it. So does a push. B1 closes the page. Changes are saved straight away.

| Page | To get here | What's on it |
| --- | --- | --- |
| **MIDI CONFIG** | SHIFT and pad 8 (second row from the bottom, right end) | Ports, channels, sync, MIDI learn, and how the knobs and fader take over |
| **INPUT CONFIG** | SHIFT and SAMPLE | Which input, how loud, and which tracks listen to it |
| **METRONOME** | SHIFT and TAP TEMPO (right side, just above the ENCODER, right button) | The click, count-in, how recording works, stems, and what new tracks start with |
| **TEXT AND TOUCH** | The MENU | Larger text, lighter or firmer pads, and the [screen reader](09-accessibility.md) |

## MIDI

MAGPIE plays from a keyboard, plays other gear, and keeps time with either. It uses the small MIDI jacks and USB. **PORT** in MIDI CONFIG picks which. If TRS JACKS turns out to be the wrong one, pick the port by name from the same list. You can plug things in at any time.

**Playing it from a keyboard.** Tracks 1 to 4 listen on channels 1 to 4. Set MIDI IN to **ALL → FOCUS** and any channel plays the track you're on.

| Engine | Notes |
| --- | --- |
| STRIKE | 36 to 43 are the eight drums, starting with the kick. 44 to 51 are the same, hit harder |
| LATTICE, WAVETABLE, SWARM | 60 is the root, and each key is one note of the tuning |
| SAMPLER | 60 is the sample's own pitch |
| STREAM, LOOPER, the slicers, and CHOP | From 36 up, one key for each slice |

Notes are recorded like pads are, and aftertouch works like leaning. The pitch wheel bends the track by two notes, and the mod wheel moves the selected macro.

**Tying a controller to a setting:** choose MIDI LEARN, turn the knob you want on MAGPIE, then move the controller. FORGET LEARNED clears them all. With PROGRAM CHANGE on, program changes choose scenes.

**Playing other gear.** NOTES OUT sends each track's notes on its channel: only what you play, or everything, with the pattern, the arp and GEN.

**Keeping time.** SYNC IN and SYNC OUT are each OFF, MIDI CLOCK or MTC. Clock carries the tempo. MTC doesn't, so set the same tempo at both ends. MAGPIE follows position as well as tempo, so it [doesn't drift](22-under-the-hood.md#following-another-clock) over a long song.

**MIDI THRU** passes on whatever comes in.

The 5 V SYNC OUT jack doesn't work yet. I haven't found how the unit's Linux drives it.

## Global controls

These work from any screen.

| To | Do this |
| --- | --- |
| Play, or stop | PLAY, bottom right corner. STOP is to its left |
| Carry on from where you stopped | SHIFT and PLAY |
| Set the tempo | Tap TAP TEMPO, or hold it and turn the ENCODER |
| Undo, redo | SHIFT and −, SHIFT and + |
| Go to a track | PAD BANK, or hold it and turn |
| Go to a scene | Hold SEQ and turn |
| Copy, then paste | SHIFT and ERASE, then the same again where it should go |
| Keep what you just played, as steps | Hold SEQ, press LOOP |
| Record what you hear to a file | SHIFT and SEQ RECORD, then PLAY |
| Silence everything | STOP, when it's already stopped |
| Find anything by name | SHIFT and a push of the ENCODER |
| Switch off | POWER, then POWER again |
| Go back to Akai's software | Hold SHIFT and STOP for a second |

### Recording a song, and stems

**SHIFT and SEQ RECORD**, or RECORD THE SONG in the MENU, records what you hear. It starts when you press PLAY, stops two seconds after the music does, and saves `MAGPIE/samples/SONG-1.wav`. It can be up to eight minutes.

**Stems** are the four tracks as separate files. Turn STEMS on in the MENU, and pick a kind:

| STEMS | What's in them | Good for |
| --- | --- | --- |
| **FINISHED** | Each track, with the whole mix's EQ and compression on it. Together they're exactly the mix | Remixes, and playing live |
| **PLAIN** | Each track before the whole mix's effects | Mixing it again on a computer |

A track that made no sound gets no file. [How finished stems add up](22-under-the-hood.md#stems-that-add-up) has the trick behind them.

### Exporting without the sound

**EXPORT THE SONG**, in the MENU, writes the same files without playing them. There's no limit on length.

![EXPORT: finished stems, plain stems, or just the mix](img/cut-export.png)

![A bar across the screen as the song is written](img/cut-exporting.png)

It works on a copy, so you can carry on playing while it goes. Nothing you change ends up in the file. Choose EXPORT THE SONG again to stop it. If you haven't put a [song](#song) together, it exports the scene you're on, once.

The files don't include MAIN VOLUME, because that's for your headphones.

### Sound to file

**SOUND TO FILE**, in the MENU, records a synth and its effects at eleven pitches and turns them into one instrument. A big sound can take a third of the processing power, and the file is far lighter, so you can use it again and still have room. It's called LATTICE-1 or whatever comes next, at the end of the list of engines.

It's a recording, so what the modulators were doing is fixed in it, and a note lasts six seconds at most. Your track isn't touched. For drums, use tape and [Tape to kit](#tape-to-kit).

### Keeping your work

**Saving.** SHIFT and pad 16, the top right pad, is **PROJECT**. SAVE AS NEW asks for a name: turn for a letter, push for the next, and B3 when it's done. B2 renames a project. Saving never stops the music.

**If the battery runs out,** MAGPIE has a copy from the last minute or so. Next time it says **IT STOPPED EARLY** and offers to carry on. It never writes over a project you saved.

![RECOVER, IT STOPPED EARLY: CARRY ON WHERE YOU WERE, or START FRESH](img/kit-recover.png)

**Switching off.** POWER asks first. Press it again, or push the ENCODER. Your session is kept.

![SWITCH OFF?: SWITCH OFF, session kept, or CARRY ON PLAYING](img/kit-power.png)

**Going back to Akai's software.** Hold SHIFT and STOP for a second. What you were doing is in PROJECT as **LAST-SESSION**. Akai's own projects and settings are as you left them.

If anything ever freezes, MAGPIE leaves by itself after a minute. Holding POWER until the unit goes dark works too.
