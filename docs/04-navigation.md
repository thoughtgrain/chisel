# 04 · Navigation

MAGPIE borrows the stock MPC Sample's own grammar, so someone who knows the stock firmware already knows where things are. **A button does what's printed on it, and SHIFT + a control does what's printed under it.** PAD BANK picks the track. K1–K3 reach three settings and SHIFT + K1–K3 the next three. The ENCODER is the cursor: it steps through whatever the screen is a list of, and a push does it. Pressing a lit view button again comes home to SOUND.

```mermaid
flowchart LR
  SO(["SOUND<br/>SAMPLE"])
  SO -- KNOB FX --> FX["EFFECTS<br/>chain + 4 modulators"]
  SO -- PAD FX --> PF["PERFORM<br/>12 pad effects · Flex Beat"]
  SO -- SEQ --> ST["STEPS<br/>steps, locks, GEN"]
  ST -- SEQ again --> SC["SCENES<br/>128 scenes"]
  ST -- SHIFT + SEQ --> SE["STEP EDIT<br/>one step in detail"]
  SO -- MUTE --> MX["MIX<br/>4 strips + main"]
  SO -- SAMPLE RECORD --> RC["RECORD<br/>into a track"]
  SO -- SAMPLE SELECT --> BR["BROWSE<br/>the card's WAVs"]
  SO -- SHIFT + ENCODER PUSH --> MN["MENU<br/>every SHIFT job"]
```

## The rules

1. **The printed label wins.** SAMPLE is SOUND, KNOB FX is EFFECTS, PAD FX is PERFORM, SEQ is STEPS and then SCENES (SHIFT: STEP EDIT), MUTE is MIX, SAMPLE RECORD is RECORD, SAMPLE SELECT is BROWSE. The SHIFT labels do what they say too: INPUT CONFIG, FLEX BEAT, METRONOME, RECALL, CONTINUE, NOTE ON, TYPE, and the sixteen pad jobs.
2. **PAD BANK picks the track.** A–D are the four tracks; hold PAD BANK and tap pad 1–4, or turn the ENCODER, to jump. In SCENES it picks the scene bank instead.
3. **Six settings a page.** K1–K3 turn the top three and SHIFT + K1–K3 the bottom three, and the active row is drawn inverted so it's clear which three the knobs reach. B1/B2 or the ENCODER turn pages. **LEVEL is always SHIFT + K2 on an engine's first page, and APX beside it on SHIFT + K3**, whatever the engine.
4. **The ENCODER is the cursor, the pads are shortcuts.** Every job on the pads is also reachable with the ENCODER, its push, B1–B3 and SHIFT. That's on purpose: MAGPIE may move to other hardware one day, and an instrument that needs sixteen pads to find its way around doesn't travel well.
5. **B1–B3 are this screen's buttons.** Their jobs print along the top of the screen, above each one.
6. **The fader has one job everywhere**, picked with SHIFT + pad 9 (FADER), as on stock.
7. **Nothing jumps.** Knobs and the fader use the takeover you choose in MIDI CONFIG: SCALED for the knobs by default, CATCH for the fader.
8. **Red is only for recording.**
9. **Pads and knobs never change the screen.** Buttons take you places; pads play or pick what the screen says they do, and knobs change the setting above them. The two exceptions ask first or say so: an EMPTY track's pads open the list of sounds, and SHIFT + a pad does the job printed under it. Turn a knob with SHIFT held and the pads go back to playing until you let go, so you can hear the bottom row as you set it.
10. **SHIFT only means the bottom row, or the printed label.** Turning the ENCODER with SHIFT held does nothing.
11. **An accident does nothing.** Hands are bigger than buttons, so:
    - While K1–K3 are turning, no button or ENCODER click can turn the page or change the screen. The wait lasts as long as the turn is slow: 0.3 seconds after quick clicks, up to 1.5 after slow ones. SHIFT, ERASE, PLAY, STOP, TAP and SEQ RECORD still work, because those belong with a turning knob. The screen says what it ignored: `IGNORED B1 · A KNOB WAS TURNING`.
    - **Buttons that take you somewhere act when you let go**, and not at all if you turned a knob or used something else meanwhile. A finger resting on PAGE − while you turn K1 used to take K1's setting away. (NOTE REPEAT acts at once, because holding it is one of its uses.)
    - For a quarter of a second after a hit, the ENCODER and −/+ are off, because they sit right beside the pads and a hard hit brushes them. While you keep holding the pad, one ENCODER click on its own is still taken as a brush, but a second one the same way counts, so you can hold a sound and turn through its effects. −/+ and the ENCODER's push wait until you let go. If a pad goes quiet without ever saying it was let go, it stops holding anything back after about half a second. In STEPS all of them stay on: holding a step and turning picks what to lock.
    - **A press has to be a whole press.** Down and then up, held at least 12 ms: shorter than that is no finger. A release with no press before it is nothing. Pads count from a velocity of 10, or 50 while a knob is turning, because a turning hand shakes the pads (PAD TOUCH on LIGHT makes those 5 and 25).
    - **SHIFT + a pad does its printed job when you let the pad go**, and not if a knob turned meanwhile.
    - **A hold has to be real before it changes what the pads do.** KNOB FX + pad only picks a slot once EFFECTS is open, and KNOB FX, PAD BANK and B2 stop counting as held after 4 seconds without being used.
    - **One wild reading isn't a turn.** If a knob suddenly says it's far from where it was, MAGPIE waits for a second reading that agrees.
    - **A turn stays with the setting it began on.** If a scene brings another engine in the middle of one, the knob waits for you to stop, rather than carry on with whatever is there now.

Rules 9 to 11 are tests: every pad pressed hard and every knob turned, on every engine and screen, and the screen has to stay where it was. So is what the screen says: a named knob has to change its own setting, and a blank one nothing. `make walk` goes further: long random sessions on every engine, where each move of the screen needs a reason. One kind of session shakes the panel on purpose, and [chapter 11](11-building.md#the-panel-sends-things-nobody-did) says why.

### Knob takeover

K1–K3 and the fader are absolute pots, so after a page or view change they're almost never sitting where the value is. MIDI CONFIG has the stock firmware's three choices, separately for the knobs and the fader:

| Takeover | What a turn does |
| --- | --- |
| **CATCH** (the fader's default) | Nothing until the knob reaches the value or passes it; from then on the value follows the knob exactly |
| **SCALED** (the knobs' default, as on stock) | The value moves toward the knob in proportion to the travel left on each side, until they meet |
| **INSTANT** | The value jumps to the knob |

The knobs default to SCALED because every turn should do something. CATCH was the first default, and it made a knob feel dead: each press of SHIFT gives K1–K3 new settings, so each one meant going to find the value first. With SCALED the value starts moving at once, from where it is, and the knob and the value meet by the end of the turn. The fader stays on CATCH, because it's mostly a level, and a level should follow the finger exactly.

While they haven't met, a hollow marker on that value's bar shows where the knob physically is. On CATCH the screen also says which way to go: `K1 · TURN DOWN TO CATCH`.

```
scaled, on knob move (pos, last):
  room  = pos > last ? 1 - last : last    # knob travel left on that side
  span  = pos > last ? 1 - value : value  # value travel left on that side
  value = value + (pos - last) * span / room
  if |value - pos| < 0.02: caught
```

### The fader

One job everywhere, as on stock, picked with **SHIFT + pad 9**: TRACK LEVEL (the default), SCENE MORPH, MACRO (the selected one), APX on the focused track's engine, or MAIN LEVEL. It takes over the same way the knobs do. In BROWSE and PROJECT it scrolls the list.

## The flow

One path runs through MAGPIE, and the same few rules hold all the way along it: **pick a sound, shape it, sequence it, change single steps, add effects, print it.**

| To | Press | Under your hands |
| --- | --- | --- |
| Pick a sound | SAMPLE, then B3; or SAMPLE SELECT for a file | The pads play it |
| Shape it | K1–K3, B1/B2 for more | The same |
| Sequence it | SEQ | The pads are steps, and **the knobs still do what they just did** |
| Change one step | Hold it, turn a knob | The same knobs, for that step only |
| Add effects | KNOB FX | The pads play it again, and the whole chain is on the screen |
| Sequence an effect | SEQ, from there | That effect's knobs, step by step |
| Print it | SAMPLE RECORD, then B3 | The track's tape |

Earlier, each screen had ideas of its own. In STEPS a knob set a note until you held a step, when it silently became a different knob. That's why locks felt broken: the screen said VEL and TIMBRE moved. So now:

- **A knob does what's written above it**, whether or not you're holding something. Holding a step narrows *what* it changes, never *which* setting.
- **What you were shaping comes with you.** SEQ from SOUND or EFFECTS opens on that same page.
- **What you last played is what a step writes**, chords and all.
- **B1 and B2 are always the page before and after**, and B3 is this screen's own button.

## HELP and the MENU

**SHIFT + ENCODER PUSH opens the MENU**: every SHIFT job by name, each with its shortcut beside it, HELP first. So SHIFT + push, push is HELP, and every printed SHIFT job is two turns and a push away without knowing which pad it lives under.

While HELP is on, nothing acts. Every control explains itself instead: press a button, pad or knob, or move the fader, and the screen shows what it does on the screen you're on. View buttons explain the view without leaving yours. The screen draws the panel, outlines the controls that have a job here, fills the one you pressed, and prints its name and job underneath. SHIFT + ENCODER PUSH leaves.

## Screens

### SOUND · SAMPLE

Home. The pads play the focused track, the knobs shape its engine six at a time, B1/B2 or the ENCODER turn its pages, and **B3 ENGINE** picks the engine. An EMPTY track says `+ ADD A SOUND`: tap any pad, or push the ENCODER, to pick one.

| Engine | The pads |
| --- | --- |
| STRIKE | Voices 1–8, accented on 9–16. The one you hit is the one the knobs edit; a pattern playing never changes that |
| LATTICE, WAVETABLE, SWARM | The scale from ROOT, or every degree of the tuning until you pick one |
| SAMPLER | A minor scale (or the one picked in 16 LEVELS), or slices with CHOP |
| STRETCH | Slices with CHOP |
| SLICER, SHUFFLE, MOSAIC, CRUMBS | [The sample, in pieces](08-instruments.md#slicer-shuffle-mosaic-and-crumbs) |
| STREAM, LOOPER | 16 slices, each a jump of the playhead |

Pressure does what TOUCH says (below). **SAMPLE again** goes to the sound's first page, from wherever you were in it. On a sample engine ENCODER PUSH **zooms** the picture: x2, x4, x8, x16, then the whole sample again. On the others it does nothing: the list that swaps the engine is only on B3, where you can't open it by leaning on something. LOOP toggles looping (SHIFT: REVERSE); on an engine with nothing to loop it opens RECORD, where LOOP again presses to tape. SHIFT + SAMPLE is **INPUT CONFIG** (below).

The last pages are the same on every synth, so they're always the same number of presses back from the first: **B1 once is TOUCH, twice 2ND, three times LEAN, four times ENVELOPE, five times EQ**. STRIKE has TOUCH and LEAN, because its drums don't take a second sound and each has its own DECAY. (SAMPLER and synths made from files have no TOUCH, so there each is one press closer.) The MENU opens each by name too.

### EQ

Every sound has an EQ, on a page of its own: **EQ LOW** (a shelf at 120 Hz), **EQ MID** and **EQ HIGH** (a shelf at 5 kHz) on K1–K3, and with SHIFT, **LOW CUT**, **MID HZ** (where MID is) and **HIGH CUT**. The line is what it does to each frequency, with the sound itself in grey behind it. When it's flat the sound goes through untouched.

**On STRIKE each drum has its own**, and the title says whose it is. Hit another drum and the page is that one's.

It's part of the sound, so it goes onto the tape with a press, and it's saved in a preset. The six are settings like the rest: a step can have its own, VALUES can draw them, and a modulator can move them. The EQ and PARA EQ effects are still there for when you want it after the drive, or more than one.

**Your own tunings and wavetables.** MENU → YOUR TUNINGS and YOUR WAVETABLES load a file from the card into USER, for the synths ([how](08-instruments.md#tuning-tables)).

**Finding a sound.** B3 on SOUND starts with what a sound is for: YOURS, KITS, BASSES, LEADS, PADS, KEYS, PLUCKS, MALLETS, BREAKS and TEXTURES, from every engine at once, with the engine's name on the right. The engines themselves are under those. It's this way round because you know you want a bass long before you know what should make it. Turning plays each one, a push keeps it (and its engine), and B1 goes back to what you had.

**Presets.** SHIFT + B3 lists only this engine's sounds: 28 to 32 built in, the everyday ones first, then yours. Turning plays each one, a push or B3 keeps it, and B1 brings back the sound you had. The first line, SAVE THIS SOUND, writes a small text file to `MAGPIE/presets/`. TUNING and ROOT stay as they are unless a preset is about its tuning, so trying sounds doesn't put the track out of tune with the song. On an engine's slot in EFFECTS it works for the second sound as well.

Three buttons light up and change what the pads play; press the lit one again to turn it off. They're under Pad modes, after TOUCH.

#### ENVELOPE

LATTICE, WAVETABLE, SWARM, SAMPLER and every synth made from a file have this page, with the same settings in the same places.

| | K1 | K2 | K3 |
| --- | --- | --- | --- |
| | ENVELOPE | ATTACK | DECAY |
| SHIFT | SUSTAIN | RELEASE | One more: VELOCITY, LEVEL or CURVE |

ENVELOPE picks the kind, and the rest set it:

| Kind | What it does | Doesn't use |
| --- | --- | --- |
| ADSR | Rises, settles to the sustain, stays there while it's held | |
| ASR | Rises and stays at full while it's held. Organs, and samples you want left alone | DECAY, SUSTAIN |
| SWELL | ADSR that rises slowly at first, like a bow | |
| LOOP | Rises and falls again and again while it's held | |
| PLUCK | Dies away, held or not. Letting go cuts it short | SUSTAIN |
| DRUM | Stays at full for a moment, the punch, then drops. Letting go changes nothing | SUSTAIN, RELEASE |
| BELL | A strike that dies in DECAY over a ring that dies in RELEASE. SUSTAIN is how much is ring | |
| 1 SHOT | A tap plays the whole shape, however short | |

A setting the kind doesn't use shows a dash, so you're never turning a knob that does nothing. STRIKE isn't here because each drum has its own DECAY, and STREAM, LOOPER and STRETCH play all the time. On SAMPLER the sixth knob is CURVE: left, the attack jumps up and eases in; right, it creeps up.

**The sound is behind the line.** Faint is the sound with no envelope, bright is what the envelope leaves of it, and the dotted line is where you let go. On SAMPLER it's the sample from START on the envelope's own clock, so you can see exactly which hit a decay cuts off. A synth's waves are far too quick to draw at that scale, so that one is close up: the shape is real, and it changes with the engine's settings, but its width isn't time. The bar on the right is how loud the note is now.

#### LEAN

Leaning on the pads moves other things on the track.

| | K1 | K2 | K3 |
| --- | --- | --- | --- |
| | FILTER | ECHO | REVERB |
| SHIFT | DRIVE | GRAINS | TO the next track |

Each goes both ways from the middle. **Right**, it's only there while you lean: the filter is shut and opens, the echo is silent and lets the note in. **Left**, it's there already and leaning takes it away. Turning one up switches its effect on, and back to the middle switches it off again. The echo is fed, not faded, so a note you lean on keeps repeating after you let go, like a send on a mixer.

For anything else, pressure is also a fifth modulator, **LEAN**, after △ □ ⬡ ○. Hold **B2** in EFFECTS or MIX, turn the ENCODER to LEAN, and turn the knob it should move. Its page in MODS has BY (PRESS, HOLD or EITHER), TIME, AMOUNT, CURVE and SMOOTH, so HOLD makes it work from how long a pad is down, for anyone who can't or would rather not press hard. It works from the pads, from MIDI aftertouch, and from pressure recorded in steps.

#### TOUCH

SOUND's last page on STRIKE, LATTICE, WAVETABLE and SWARM: press B1 from the first page. It's how a sound answers the hand, note by note:

| | K1 | K2 | K3 |
| --- | --- | --- | --- |
| | INTO | HOLD | TIME (STRIKE: RATE) |
| SHIFT | HIT | PRESS | TAIL (STRIKE: AFTER) |

The first press and its force decide how a note starts: **HIT** is how much a harder hit is brighter and snappier, not only louder. What happens next is a path from there to somewhere else, and **INTO** is where. **HOLD** is how far time alone takes it, over **TIME**; **PRESS** is how far leaning takes it, straight away. **TAIL** makes a tap stop short and a long hold ring on. They're separate on purpose, so a pluck that grows into a pad is one setting of it and not the only thing it can do.

| INTO | Where a held or leaned-on note goes |
| --- | --- |
| PAD | A pluck underneath, two warm detuned voices rising out of it to each side |
| BRIGHT, DARK | The tone opens or closes |
| GROWL | It folds and drives |
| SWELL | It starts quiet and rises |
| VIBRTO | It starts to shake |
| OCTAVE | An octave above fades in |
| BREAK | It moves up through APX |

A drum you're holding goes on being held through the beat: the pattern can hit it again, but it can't lift it.

On STRIKE, INTO is chosen **per drum**, and **NATURL** does what the player's stick, mallet or hand would do there:

| Drum | Held |
| --- | --- |
| BD | The beater stays on the head: shorter and drier |
| SD | A press roll that dies away unless you lean on it, and swells as you do; BRUSH stirs the head |
| TOM | A hand leans on the head: shorter, and higher the harder it leans |
| RIM | The stick bounces, sooner and softer each time |
| Hats | The foot or a hand closes them |
| CLAP | More hands join in |
| PERC | COWBEL and BELL are held and damped, ZAP repeats, GLITCH sticks |

Any drum can have DAMP, ROLL, BOUNCE, STIR, BEND or FREEZE instead. RATE is strokes a second, and AFTER how long a press still counts as a tap. In the sequencer a step is a tap, unless its LENGTH runs past the step: then it's held, so rolls and damped hits can be written as well as played. SEQ RECORD writes the pressure as well, and it can be drawn on STEPS (B3 twice).

The picture draws the note: dim for a tap, bright for a hold, a marker for the note under the finger and a bar for how hard it's pressed. At 0 everything is as it was, and projects from before TOUCH load that way.

#### 2ND: a second sound that comes in

The page before TOUCH, on the synths and SAMPLER (B1 twice from the first page). Not on STRIKE: a held drum does what a held drum does, and a synth under it only gets in the way. TOUCH changes the note under the finger; 2ND keeps that note as it is and **can** bring another one in beside it, when it's held or leaned on. A tap never does. So a kalimba stays a kalimba, and a glitchy pad arrives under the notes you stay on.

| | K1 | K2 | K3 |
| --- | --- | --- | --- |
| | 2ND | BY | AFTER |
| SHIFT | LEVEL | FIRST | GLITCH |

**2ND** is OFF, PAD, GLITCH, GLASS, DRONE or SAMPLE. **BY** is what brings it in: HOLD, LEAN or EITHER. **AFTER** is how long a hold has to be (0.15 to 3 s). When leaning brings it in, how hard you lean is how loud it gets. **FIRST** is how much of the first sound stays: STAYS is all of it, and lower lets the second take over. **GLITCH** is its APX.

It's decided note by note, so one held note in a run of taps is the only one that gets it. The second sound follows the first's TUNING and ROOT.

The five choices are only starting points. The second sound is a whole engine, in slot 2 of EFFECTS, so every setting, TOUCH page, lock and modulator works on it, and a push there swaps it for LATTICE, WAVETABLE, SWARM or SAMPLER. For SAMPLE, SAMPLE SELECT loads into it when you're on this page (B2 says **TO: 2ND**). Both sounds go through the track's effects and onto its tape, and it doesn't use up an effect slot.

Picking one turns TOUCH's HOLD and PRESS down on the first sound, because the point is that it stays what it is. Turn them back up to have both.

In the sequencer it follows the step: a short one is a tap, and a long or leaned-on one brings it in.

#### Pad modes

- **16 LEVELS** on **LOOPER and STREAM** moves the loop, because it's already playing: **SCALE** and **TUNE** put it at sixteen pitches (speed and pitch together, like tape) with pad 8 as it was, and **VELOCITY** at sixteen levels with pad 16 as it was. It stays where the last pad put it, and turning 16 LEVELS off puts it back.
- **16 LEVELS** on everything else lays the pads out as a scale: ROOT, SCALE and OCTAVE on the knobs, VELOCITY, LEVEL and APX under them, B1/B2 or the ENCODER for octaves and B3 for the next tuning. There are [22 scales](#scales). **SHIFT + B3 is ALL TRACKS**: this root and scale on every synth, and on any you add later. **SHIFT + 16 LEVELS is TYPE**, as on stock: **SCALE**, **VELOCITY** (the last note played, at sixteen strengths from soft on pad 1 to full on pad 16) or **TUNE** (the last note, −8 to +7 from it).
- **CHOP** puts 4, 8 or 16 slices of a SAMPLER or STRETCH sample on the pads (B1–B3 pick how many; K2/K3 are START and LENGTH). **SHIFT + CHOP is NOTE ON**: slices play while held, or play out to their end.
- **NOTE REPEAT** is the focused track's arp. Press it to latch the arp, or hold it to play it only while held.

**The arp.** Its 16 settings sit on three pages of six, and the ENCODER turns them:

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | MODE | RATE | OCTAVES | LATCH | GATE | CHORD |
| 2 | REPEAT | HUMAN | HITS | STEPS | ROTATE | MUTATE |
| 3 | PROB | RANDOM | JUMP | LOOP | | |

A synth starts on UP, one held note after another. Drums start on CHORD, everything held on every 1/16, because on drums that's a roll, and it's what the button says. A tap always plays once, however short, and with the sequencer stopped it plays at once instead of waiting for a beat. HITS, STEPS and ROTATE are a Euclidean rhythm that MUTATE lets drift; PROB, RANDOM and JUMP add chance, and LOOP replays the same random choices every N steps so a phrase you like comes back. B1/B2 make the rate slower or faster, B3 and SHIFT + NOTE REPEAT swap straight and triplet. The arp takes whatever the track holds: pads, MIDI notes, and the sequencer's notes.

### Scales

CHROMATIC, MAJOR, MINOR, DORIAN, PHRYGIAN, **LYDIAN**, MIXOLYDIAN, LOCRIAN, HARMONIC MINOR, MELODIC MINOR, LYDIAN DOMINANT, LYDIAN AUGMENTED, PHRYGIAN DOMINANT, DOUBLE HARMONIC, HUNGARIAN MINOR, MAJOR and MINOR PENTATONIC, BLUES, HIRAJOSHI, IN SEN, WHOLE TONE and DIMINISHED.

Turning K2 on 16 LEVELS says what's in each one, so LYDIAN is `1 2 3 #4 5 6 7`. The scale belongs to the track and is saved with it. The pads play it, a step's NOTE knob stops only on its notes, and GEN stays inside it. In a tuning with more notes than twelve, each note is the nearest that tuning has, so LYDIAN in 19-EDO is still Lydian, with that tuning's flavour. The tunings that aren't built on an octave of twelve or more (PELOG, SLENDRO, BOHLEN-PIERCE) are scales already, so they play as they are.

### EFFECTS · KNOB FX

The track's chain. The pads keep playing the sound, so you hear what you turn. **Hold KNOB FX** and they're the chain: 1–12 the slots (pad 1 is the engine), 13–16 the four modulators (△ □ ⬡ ○).

**Presets for every effect.** SHIFT + B3 lists them for the one you're on, 5 to 10 each, and they work like a sound's: turning plays each one, a push keeps it, B1 goes back, and the first line saves yours. If the effect was off, the list turns it on so you can hear it, and off again if you go back.

| To | With the ENCODER | With KNOB FX held |
| --- | --- | --- |
| Pick a slot | Turn | Tap its pad |
| Change what's in it | Push | SHIFT + KNOB FX (FX SELECT) |
| Add an effect | Turn past the last slot to **+ ADD**, push | Tap the pad after the chain |
| Move an effect | Hold the push and turn | Hold its pad, tap another |
| Remove | ERASE + push | ERASE + its pad |
| Edit the modulators | **B2 MODS**, then turn | Tap 13–16 |
| Map a modulator | Hold **B2** and turn a knob (or SHIFT + B2 to leave it on, B2 to end) | Hold its pad and turn a knob |

B1 turns the slot's page, B3 turns it on or off. A new track has no effects, and four is the most. A project saved before the limit keeps all it had; it just can't have another until it's under four. If you liked having GRAINS, RESONATOR, DRIVE and ECHO waiting on every track, **NEW TRACKS** in the METRONOME page brings that back. The list greys out anything that won't fit. It also names Akai's own Knob FX plugins at the bottom, to say they only run in the stock app: MAGPIE replaces that app, so it can't host them.

**CHAINS** (B1 on + ADD, B3 on the engine's slot, or the first line of the list) puts two or three effects on at once, already set up to work together: DUB, SHIMMER, CLOUDS, TAPE, PUNCH and seven more. Turning plays each one, a push keeps it, B1 goes back. After that they're ordinary effects, yours to change, and there's room to add at least one more. **With effects on the track, the first line is SAVE THIS CHAIN**: push, name it, and it's in the list on every track and in every project, marked YOURS. B2 renames it. It's a small text file, `MAGPIE/presets/NAME.chain`, so you can copy it to someone else's card. It keeps the effects and how they're set, and not the modulators or LEAN, because those belong to the sound. A chain takes the place of the effects that were there, and the steps' own values for those go too. SHIFT + − brings both back.

Effects written as `.efx` files are in the same list, marked FILE ([Your own synths, effects and drums](13-modules.md)).

**What's on.** The chain runs along the top, left to right as the sound goes through it. A filled square is on, a hollow one off, and the one you're on is inverted. Turning a knob of an effect that's off says so.

**From SOUND: SHIFT + B2, MAP.** The knobs then choose what a modulator moves, on the sound itself, and the ENCODER picks which modulator. B3 SET UP opens its settings and B2 ends it. A setting that's being moved wears the modulator's shape beside its name.

**Modulators.** WAVE, RANDOM, FOLLOW, ADSR or SEQ, with RATE, AMOUNT, SHAPE and GLIDE on the knobs. B1 is UNMAP (on a SEQ it's STEPS: its sixteen values on pads 1–12, hit harder for more; ERASE + B1 unmaps it), B2 goes back to the chain, B3 switches bipolar and unipolar. A SEQ runs on its own clock, so a 5-step SEQ over a 16-step pattern drifts against it on purpose.

### PERFORM · PAD FX

Pads 1–12 are effects you lean on, and 13–16 are the engine's actions (RETRIG, FREEZE, REVERSE, REC and so on, depending on the engine). Press harder for more, and let go and the echoes finish by themselves. They work on any track: if the effect isn't in the chain, the pad brings its own for as long as you hold it, and it never shows in the chain. If it's there already, the pad pushes yours further. A dark pad means there's no DSP left for it.

**B3 SETS** changes what all twelve do: CLASSIC, DUB, GLITCH, LO-FI or SPACE. Turn to hear them, hold pads to play them, push to keep one. The set is saved with the project, and K3 AMOUNT changes how far one pad goes.

The ENCODER picks the pad for the knobs and the fader. B1 LATCH holds pads where they are, B2 TEMP starts temporary changes and goes back on the second tap (hold it and turn the ENCODER for how long going back takes), and SHIFT + B3 lets every pad go.

**SHIFT + PAD FX is FLEX BEAT**, as on stock: momentary effects on the main output.

| Pad | Flex |
| --- | --- |
| 1–4 | Repeat 1/4, 1/8, 1/16, 1/32 |
| 5 | Reverse |
| 6 | Half speed |
| 7 | Tape stop |
| 8 | Gate |

Hold a pad for as long as you want it. Without pads: the ENCODER (or B1/B2) picks one and a push or B3 holds it on until the next push. PAD FX again goes back to the effects.

### SCENES · SEQ, SEQ

128 scenes, 16 per bank, PAD BANK through banks A–H. A scene is a section of a song: every track's engine, effects, modulators, arp, samples, mix, mutes, steps, GEN and tape. **You're always in one, and what you change belongs to it.** Going to another scene keeps this one as it is now, so a verse and a chorus can each have their own part without storing anything twice. (Changes made by MORPH or TEMP aren't kept, because they're meant to go away again.)

Each scene starts from the top: its patterns and tapes begin at their first step on the bar it launches. An effect both scenes use keeps ringing across the change. One that only the old scene had gets nothing new, and its echoes ring out over the next scene for up to eight seconds.

When a sound should be the same all through the song, **SHIFT + B2, SOUND TO ALL**, copies the focused track's engine and effects into every scene. SHIFT + − gives them their own back. A scene with too little DSP left keeps what it had, and the message says so.

If a track is recording into LOOPER or STREAM when the scene changes, it carries on, and joins in again at the next change. What it recorded belongs to the scene it began in.

Tap an empty pad to store, which starts the new scene as a copy of this one; tap a stored one to cue it, and it launches at the next bar, beat or straight away (**B2** picks).

**The pad of the scene you're in** puts its sound and mix back to how they were when you came to it. That's a quick way out of a tweak that went wrong, and a bad surprise if you didn't mean it, so it asks first. Press again within five seconds to undo your changes, or tap an empty pad and they're kept as a new scene. Steps, engines and which effects are on stay as they are. If nothing's changed, it doesn't ask. If another scene is waiting to come in, the pad of this one means *stay here*.

The ENCODER moves a cursor across the cells and a push does the same; ERASE + push (or ERASE + pad) clears one. **B3 RANDOM** cues any other stored one. The knobs set the focused track's LENGTH, SPEED and SWING, and the TEMPO. With the fader on SCENE MORPH, it crossfades every setting from the playing scene to the cued one. Engines and effects can't be halfway between two kinds, so ones that differ change when the fader arrives. Bring it back down to start the next one.

**From any screen: hold SEQ** and the pads are the scenes. Tap one, or turn, and let go, and you're back where you were. The bottom line of SCENES always says what a push will do, because on a stored scene it opens it and on an empty one it keeps what you have.

**B1 SONG** puts scenes in order. Tap them one after another, or turn to a part to change it: K1 is how many bars it lasts (1, 2, 3, 4, 6, 8, 12, 16, 24 or 32) and K2 which scene. PLAY starts from the top and stops at the end, and a push plays from the part you're on. **B2 LOOP PART** goes round one part until you press it again, so you can work on a chorus without sitting through the verse. While the song plays, how much is left is in the corner of every screen.

### STEPS · SEQ

The track's pattern, a step to a pad, with its sound still under the knobs. On STRIKE it opens on the drum you hit last, so it's hit the snare, SEQ, and write the snare. SEQ again is SCENES, and it goes back and forth between the two. SAMPLE brings you home. Every sequenced track (STRIKE, SAMPLER, STRETCH, LATTICE, WAVETABLE, SWARM) has a pattern of up to 128 steps (8 bars) with its own LENGTH, SPEED and SWING, so polymeter falls out of it. STREAM and LOOPER run on their own clock and take no steps; an EMPTY track has none.

**What the lights say.** A dark pad is an empty step and a bright one plays. Empty steps don't glow dimly in the same color, because on real pads the two look alike.

| Pad | The step |
| --- | --- |
| Dark | Empty |
| Track color, full | Plays |
| Track color, low | A longer note is still sounding |
| White, low | Another drum plays here, or only a setting changes |
| White, full | The one you're holding, or the one playing |

**What's on the screen.** The three buttons are tabs, and the lit one is where you are: **NOTE** is one step's note, **SOUND** the sound itself (on STRIKE it has the drum's name, and with an effect, the effect's), and **VALUES** one setting across the steps. All three show the same sixteen steps, the ones on your pads, in the same columns, so a value is always under its step.

- **The title says what's on the step**, whichever tab you're on: `STEP 5 · D#3 F3`, `STEP 5 · BD SD` or `STEP 6 · EMPTY`. When nothing plays there, the note's knobs show a dash, because there's nothing to set yet.
- **A synth's steps show the tune:** notes sit higher or lower by pitch, and a long one carries on as a bar. A step inside it says `D#3 HELD`, and where it's held from.
- **STRIKE shows all eight drums** by name, with the one you're on picked out.
- **Past sixteen steps, a strip along the top is the whole pattern.** The box is the sixteen you're looking at.

**Which sound the knobs are on.** SEQ keeps whatever you were shaping. SEQ + SAMPLE is the steps with the sound, and SEQ + KNOB FX the steps with an effect, then the next one that's on.

**Capture: SEQ + LOOP.** MAGPIE remembers the notes you play while the song runs, recording or not. LOOP lights when there's something to keep. SEQ + LOOP turns it into steps, with the timing, how long you held each note and how you leaned. A track with no steps gets a pattern as long as what you played, or as long as the other tracks if they go round in something like twelve bars; one with steps gets the last time round, on top of what's there. It still works after STOP, and SHIFT + − undoes it. It's forgotten when you change track, scene or sound, when PLAY starts again, and after half a minute without playing. Two bars of silence start a new one, and **ERASE + LOOP** forgets it now. LOOP by itself keeps the sound of what you played instead ([tape](#record-and-tape--sample-record)).

**Writing steps, three ways.**

1. **Tap.** An empty step gets what you last played: a note, or a chord of up to four. The bottom line says what (`TAP ADDS 0 +2 +4`). Tap again to take it away. To pick another note or drum without leaving, **hold SAMPLE** and the pads are the instrument until you let go. With SAMPLE held the ENCODER does it too.
2. **Start and end.** Hold the step where a note starts and tap the one where it ends. The same end again makes it one step. The end can be on another page: keep holding, press +, tap.
3. **Chord after chord.** Press **SEQ RECORD** with the sequencer stopped. The pads become the instrument, and whatever you play goes into the current step when you let go, then the cursor moves on. Holding the chord and turning the ENCODER sets how many steps it lasts, and that stays for the next one. Turning it with nothing held leaves a gap. Drums hit together land together. Leaning on the pads is written too. SEQ RECORD again, and the pads are steps.

**Past sixteen.** − and + go to the 16 steps before or after, and the ENCODER crosses over by itself. **+ on the last ones asks, and + again adds 16 more.** ERASE + − takes the last 16 off. While it plays, the sixteen on the pads follow the music. Touch a step or a knob and they stay with you, then follow again after four seconds (**STEPS FOLLOW** in METRONOME: OFF, ALWAYS, or after 2, 4 or 8).

**One step.** Hold it and turn a knob. The title says which step and what's on it, the labels stay as they were, and the value you turn gets a `*`. While the sequencer's stopped the step also sounds for as long as you hold it, with its own settings, so you hear what you're turning. Up to 8 settings a step, on any device: the ENCODER, with a step held, goes from the sound to its effects. A step with a setting and no note changes the sound without playing. ERASE and a knob puts one back, and with no step held, ERASE and a knob makes that setting the same on every step.

A step's own setting lasts until the next step that plays, so a long note keeps it all the way.

**What the knobs set on each tab.** The lit tab's button again goes to its next page, and on SOUND, from the last page to each effect that's on:

| Tab | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| NOTE 1 | NOTE (STRIKE: DRUM) | VEL | LENGTH | CHANCE | COND | NUDGE |
| NOTE 2, MORE | RATCHET | CHORD | ACCENT | STEPS | SPEED | SWING |
| NOTE 3, PRESSURE | PRESS | SHAPE | LENGTH | | | |
| SOUND | As on SOUND or EFFECTS | | | | | |
| VALUES | Which setting | This step's | The rest's | | | |

**VALUES is one setting across all sixteen steps**, as bars. It's how you sequence a filter the way you'd sequence notes. K1 (or B3 again) goes through everything a step can have: VEL, LENGTH, CHANCE, RATCHET, NUDGE and PRESS, then every setting of the sound and of each effect. It opens on the one you turned last. A solid bar is a step with a value of its own, and a thin line is one that follows the rest. Below them, a solid block means something plays there and a dash means nothing does. The pads and the ENCODER pick a step without adding or removing any, K2 sets it, and K3 moves all the ones that follow. ERASE + a pad puts a step back with the rest; ERASE + K2 does all of them.

On a synth, holding a step puts a small version of the same under the grid: the setting you turned last, step by step.

**Four ways to make a setting move**, since they overlap:

| | Best for |
| --- | --- |
| Hold a step, turn | One or two steps that should be different |
| VALUES | Seeing and drawing the whole line |
| SEQ RECORD, PLAY, and turn | Playing it by hand |
| A modulator (SHIFT + B2 on SOUND) | Movement that isn't tied to the steps, or drifts against them |

COND plays a step only on some passes: FILL, !FILL, FIRST, !FIRST, or A:B (pass A of every B). CHORD stacks up to three more notes, scaled to the track's tuning. With SHIFT held, B1 is **FILL**, B2 is **ROWS** (STRIKE's eight, or 4, 2 or 1 larger) and B3 is **GEN**.

**Velocity and pressure** are two things. VEL is how hard the note is hit, one number. PRESS is how it's leaned on while it lasts, a curve, and the PRESSURE page draws it. SEQ RECORD writes it as PLAYED. Without pressure pads, PRESS sets how hard and SHAPE is RISE, FALL, SWELL or WAVES. A step that has any gets a line along its floor on the grid. What leaning does is up to TOUCH, 2ND and LEAN. A drum step has to be longer than 1, because a tap can't lean.

**STEP EDIT · SHIFT + SEQ** is the same screen with a step held for you, so it needs one hand. A pad or the ENCODER **picks** a step (a pad plays it too, when the sequencer's stopped), the knobs change only that one, and a push turns it on or off. SEQ goes back.

**Live recording.** SEQ RECORD arms it. **REC LENGTH** (in METRONOME) decides how long a first take is:

- **AUTO**: drums go round at the pattern's length, so you can add hits each time. Anything else runs on until you press SEQ RECORD again or STOP, up to 8 bars, and ends at 1, 2, 4 or 8. If you've set STEPS to something other than 16 yourself, that's kept.
- **PATTERN**: always goes round.
- **AS PLAYED**: always runs on, drums too.

A take lines up with the longest loop already playing, so PLAY starts them together. Recording over a pattern that has steps always goes round. While playing, pads write notes and their pressure, notes inside one step become a chord, and knob moves write locks. **REC QUANTIZE** (SHIFT + pad 10, or in METRONOME) puts notes on the nearest step, or, off, keeps how early or late they were as NUDGE. **TIME CORRECT** (SHIFT + pad 14) puts every note of the track back on its step. With COUNT-IN on, PLAY counts a bar in first. SHIFT + SEQ RECORD records the main output to a file instead.

**Taking it back.** SHIFT + − undoes a recorded take (a pause of four seconds starts a new one), a toggled or cleared step, a paste, a press to tape, and anything [ERASE](#erase) cleared.

**GEN.** SHIFT + B3 opens GEN, and SEQ goes back to the steps. It opens **off**, so looking at it changes nothing, and **turning any knob or pressing B3 NEW starts it**. The top right says ON or OFF. It's the track's algorithmic sequencer: instead of placing steps, you set rules, and every step asks the rules whether it plays and what. Its 24 settings sit on four pages of six (B1/B2, the ENCODER or −/+ turn them):

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | MODE | STEPS | PULSES | ROTATE | ROOT | CHORD |
| 2 | HARMONY | VOICING | STYLE | MELODY | PHRASE | RANGE |
| 3 | REPEATS | TIME | OFFSET | PACE | VELO | ACCENT |
| 4 | SUSTAIN | TIMING | CHANCE | RANDOM | MUTATE | LOOP |

PULSES spread as evenly as they go over STEPS (a Euclidean rhythm, up to 32), turned by ROTATE. ROOT, CHORD, HARMONY and VOICING are a chord that moves through a progression a cycle at a time (STAY, I-IV, I-V, POP, MINOR, MIXO, 2-5-1, 4THS), in the track's own tuning. STYLE, MELODY, PHRASE and RANGE turn chord tones into a line. REPEATS, TIME, OFFSET and PACE are note repeats; VELO, ACCENT, SUSTAIN and TIMING the groove; CHANCE, RANDOM, MUTATE and LOOP the chance, with LOOP repeating everything every 1–16 cycles so a happy accident comes back.

It's deterministic: every choice is a hash of the step and the seed, so the same settings always give the same sequence. **B3 NEW** picks a new seed.

**MODE** combines GEN with the steps you placed by hand, as a boolean, one step at a time. K1 on GEN's first page sets it, and the step grid draws GEN's pulses faintly behind your steps when they'd add notes:

| MODE | What plays |
| --- | --- |
| OFF | Your steps only |
| JOIN | Either; where both would play, your step wins |
| REPLACE | GEN only |
| AND | Your steps, but only on GEN's pulses |
| XOR | Either, never both: a pulse silences a step and a step silences a pulse |
| MASK | Your steps, except on GEN's pulses |

AND and MASK don't add notes. They use GEN's rhythm as a gate on yours, which is a quick way to thin out a busy pattern or carve holes in it.

**GEN locks.** Hold a step on the GEN page and turn a knob: that GEN setting is locked on that step like any other lock.

GEN plays on SAMPLER around middle C and on the synths in degrees of their tuning. If you've picked a scale, its notes stay in it.

**On STRIKE it writes a beat.** A line of notes spread over a drum kit isn't one, so drums have their own rules: each drum has the places it usually goes in a style, and STYLE (SHIFT + K1) picks HOUSE, BEAT, BREAK, TRAP or LATIN. PULSES is called **HOW BUSY**, and goes from a kick and a snare to a hit on nearly everything. The settings about chords and melody are gone, which leaves 15 on three pages, and the picture is the beat, a row for each drum. JOIN works drum by drum, so you can write the kick and let GEN add hats. GEN feeds the arp like the sequencer does, and its settings are saved with the project.

**PRINT.** SHIFT + B3 on the GEN page (the label says PRINT while SHIFT is held) writes what GEN and your steps play together into plain steps, and turns GEN off. It prints the pass that's playing, or the first pass when stopped, so what you hear is what you keep. Each step is worked out the way the sequencer does it: its GEN locks first, then MODE. Steps MODE silenced are cleared, and their locks go with them unless GEN plays there. GEN's notes become the step's note and chord (up to four notes, kept exactly, even off the chord list), or STRIKE voices with their accents, along with its velocity, gate and TIMING as micro-timing. Repeats that all fit inside the step become a ratchet; longer ones are written onto the later steps they land on, with their OFFSET, as long as those steps are free. The GEN locks are folded in and removed.

Because GEN changes from cycle to cycle and a print keeps one pass, you set LENGTH first if you want more of it: a 128-step pattern catches eight cycles of a 16-step GEN, and its harmony moving. SHIFT + − undoes a print, and SHIFT + + redoes it.

### MIX · MUTE

MIX has four pages, and **B1 and B2 go through them** like they do on SOUND: **TRACKS, MAIN, EQ, OTT**. It opens on TRACKS, and B1 from there goes straight to OTT.

**On TRACKS** the ENCODER picks the track, **B3 mutes it** and SHIFT + B3 solos it. The knobs are LEVEL, PAN and FILTER, and SHIFT + knobs the sends to the other three tracks. Holding B2 and turning a knob maps a modulator to one of them. A solo silences every track that isn't soloed. SHIFT + MUTE is UNMUTE ALL.

The pads are shortcuts on all four pages: 1–4 mute, 5–8 solo, 9–12 monitor the input, one per track.

**Pages 2 to 4 are the whole mix**, everything after the tracks are added together:

| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- | --- | --- | --- |
| MAIN | LEVEL | COMP | WARMTH | BASS | WIDTH | DSP (to read) |
| EQ | 100 HZ | 300 HZ | 1 KHZ | 3 KHZ | 10 KHZ | AMOUNT |
| OTT · LIMIT | OTT | TIME | COLOR | LIMIT | | |

BASS lifts what's around 60 Hz. WIDTH goes from mono at 0 to twice as wide at 200, and leaves the lowest notes in the middle. WARMTH is a soft overdrive. AMOUNT turns the whole EQ down without losing its shape.

**The grey shape behind the EQ** is the whole mix as you hear it, from 20 Hz to 20 kHz. On a sound's own EQ page it's only that sound, after its EQ, and on STRIKE only the drum you're changing. It jumps up at once and falls slowly, so you can read it.

**OTT** splits the mix into lows, mids and highs, and in each one turns down what's loud and turns up what's quiet. Its three knobs are laid out like the Dirtywave M8's:

- **OTT** is how much. Up to 50% it's added under the mix. Past that the mix itself fades out, and at 100% there's only OTT.
- **TIME** is how fast it reacts, from 10% to 1000%. Short is dense and gritty, long is smoother.
- **COLOR** leans it to the lows (LOW) or the highs (HIGH).

The line in the picture is how far each band is being moved right now. OTT comes **first, before the EQ**, which is where the M8 has it too. If the EQ came first, OTT would hear the boost as too loud and turn it back down. So it's squash first and shape after, and the order of everything is OTT, EQ and BASS, WIDTH, WARMTH, COMP, LEVEL, limiter.

**LIMIT** is the very last thing before the output, and it's there so nothing can clip. What you set is how early it starts:

- **0%**, where a new project starts, leaves everything alone until it's about 3 dB from full, and only rounds off what's above that.
- **100%** rounds everything a little, however quiet. It's thick on drums. On chords it's rough, because bending several notes at once makes extra ones that nobody played.

LEVEL on MAIN is how hard you push into it. MAGPIE used to be at 100% with no way to change it, so a project saved before v0.7.2 opens at 100% and sounds the way it did. Turn it down if its chords sound dirty.

**B3 PRESETS**, on any of those three pages, has 18 places to start: FLAT, WARM, CLEAR, BRIGHT, AIR, PUNCH, DEEP, SMILE, FORWARD, WIDE, LOUD, TAPE, DUSTY, SMALL SPEAKER, NIGHT, OTT, HYPER and RADIO. Turning plays each one over the song, a push keeps it, and B1 goes back. They leave LEVEL, COMP and LIMIT alone, so you can compare them, and only OTT and HYPER use OTT, so the others turn it off. The idea came from the Polyend Play, which has presets like this for its whole mix. The addition here is changing one in place: turn any knob, the name gets a star, and the first line of the list saves it to the card as `MAGPIE/presets/MAIN-1.main`, a small text file.

It belongs to the project, not to a scene, because it's the sound of the record.

### RECORD and TAPE · SAMPLE RECORD

Every track has a **tape**: a loop that plays beside its engine, before the effects. The idea is to loop on something quickly. You pick drums, play or sequence a beat, and press it. The beat goes on, and the engine is free for a layer over the top, or for another sound altogether on the same track.

| | |
| --- | --- |
| **LOOP**, or **B3 PRESS** here | The last bars the track played go onto the tape. Its steps and GEN come off the engine |
| Again | Another layer on top |
| **B2 LIFT**, or SHIFT + − | The last layer comes off, and its steps go back |
| **ERASE + B2** | Wipes the tape (B2 brings it back) |
| **SHIFT + B3 TO KIT** | [Cuts the loop](#tape-to-kit) at its hits, onto STRIKE's drums |
| **SAMPLE, B3** and a slicer | Moves the loop into [SLICER, SHUFFLE, MOSAIC or CRUMBS](08-instruments.md#slicer-shuffle-mosaic-and-crumbs) |
| K2 BARS | AUTO, 1, 2, 4 or 8 |
| K3 TAPE | Its level, down to OFF |

Nothing has to be armed: MAGPIE keeps the last 32 seconds of every engine, with the beat each moment fell on. So a press can come late, in the middle of a bar, and the loop is still in time. AUTO takes as many bars as the steps need, or for something played by hand, from the bar the first note fell in to the one the last did.

```
press(track):
  bars  = steps ? shortest of 1,2,4,8 the pattern fits a whole number of times
                : bars from the first note played to the last, rounded up to 1,2,4,8
  loop  = the last `bars` of what the engine played, each sample placed by its beat
  tape  = tape + loop          # the shorter one repeats
  steps, GEN, held notes: off the engine, kept for LIFT
```

The tape runs with the song, and like tape, changing the tempo changes its pitch. Effects stay live on it. STREAM, LOOPER and STRETCH play by themselves, so pressing one leaves the track EMPTY with the loop on its tape. On SAMPLER and STRETCH the LOOP button loops the sample, as on stock, so B3 here is the way to press those.

#### Tape to kit

**SHIFT + B3** on RECORD (or TAPE TO KIT in the MENU) turns the loop on a track's tape into a drum kit that plays it. It works on anything you've pressed, and on a loop from the card: SAMPLE SELECT, with B2 on TO: TAPE.

![RECORD with a loop on the tape and SHIFT held: B3 says TO KIT](img/kit-tape.png)

[Listen: a loop, then the kit made from it with the kick down, the snare up, and a roll by leaning on its pad](audio/kit-played.mp3)

1. It finds every hit, by listening for sudden jumps in the whole sound and again in just the top of it. That second pass is how it hears a hi-hat over a kick that's still ringing.
2. Hits that sound alike become one drum. It compares how low, middle and high each one is and how long it rings, after taking away whatever was already sounding.
3. Each group goes on the drum it's most like, so a kick lands on BD and the hats still choke each other. It keeps the loudest hit with the most room to ring.
4. The hits become steps, with how hard each was, and NUDGE for the ones off the grid. PLAY gives you the same loop, and now you can change it.

Drums it had nothing for keep their synth. The tape comes off, because the steps play it now, and **SHIFT + −** puts everything back. A loop with a voice or chords all the way through has no clear hits, so chop those on SAMPLER or STRETCH instead.

**Recording from outside.** The ENCODER picks the track, and a push starts or stops a take (pads 1–4 do the same). K1 picks where it records from: the input, another track (after its effects, before its fader) or MAIN. A track that isn't a LOOPER or STREAM becomes a LOOPER for the take; if it has a sound already it says so first, and a second tap goes ahead. **B1 MONITOR** hears the input through the track. A track can't record itself.

**SHIFT + SAMPLE RECORD is RECALL**, as on stock. MAGPIE always keeps the last 25 seconds of input, so a take you didn't arm is still there: RECALL puts it, with the silence before it trimmed, on the focused track (as a SAMPLER if its engine takes no sample) and saves it to the card as `RECALL-T1-….wav`.

### BROWSE · SAMPLE SELECT

SAMPLE SELECT lists the WAVs in `MAGPIE/samples/` on the card (16, 24 or 32-bit, or float; mono or stereo; any sample rate) and loads the one you pick. **B2** says where it goes: **the drum you hit last** on [STRIKE](08-instruments.md#your-own-samples), where the pads pick another, **TO: ENGINE** (a STREAM, LOOPER, SAMPLER or STRETCH), **TO: TAPE**, as the track's loop, fitted to the nearest 1, 2, 4, 8… bars (which changes its pitch if its tempo differs; STRETCH is the engine that doesn't), or **TO: DISC**, played straight from the card by STREAM however long it is. On an engine that takes no samples it starts at TAPE. PAD BANK changes the track it's for and keeps your place in the list. SHIFT + SAMPLE SELECT saves the track's sample.

**Memory, not the card.** Samples are read into memory once and played from there. An SD card can stall for tens of milliseconds, which is an audible dropout in a 2.9 ms audio period, and everything MAGPIE does jumps around a sample (STRETCH's grains, LOOPER's ROTATE, SAMPLER voices starting anywhere, reverse). Sound keeps playing while a file is read; only the final hand-over waits for the audio thread.

**One copy.** A loaded sample is shared: projects, copy and paste, undo and other tracks all point at the same audio, and engines play it in place. The only time it's copied is the moment you start recording or overdubbing into it on STREAM or LOOPER, so the shared sample never changes underneath anything else.

**A memory budget.** All the samples in memory together get 1 GB of the unit's 2 GB (it has no swap, so running out would end MAGPIE, not slow it down). A load that won't fit says what it needs and what's free, and the status after every load says how much is left.

**Long files on STREAM play from the card.** On STREAM, a file longer than 60 seconds isn't loaded: a reader thread decodes it a few seconds ahead of the playhead and loops the region itself, so an hour-long recording costs a few hundred KB. The picture shows FROM CARD and the file's overview. Because the audio isn't in memory, a card stream plays forward only: REVERSE and recording are off, ZOOM shows the whole file, and FREEZE holds the last quarter beat played. Moving START jumps there with a moment's silence while the reader catches up. Load a file under a minute (or trim it) to get everything back; on the other engines, long files load into memory when they fit the budget.

**STREAM records to the card.** On an empty STREAM, or one playing a file from the card, REC records a **take** straight to the card: `MAGPIE/samples/TAKE-T3-001.wav` and on, 24-bit stereo, as long as you like (a WAV tops out at 4 GB, about 4½ hours). The audio thread only copies into a buffer; another thread writes the file, so a slow card drops frames rather than stalling the sound. The picture shows the take's level scrolling in and a tape counter, in red. REC again finishes the file and it plays straight away: from memory if it's under a minute, from the card if it's longer. RESAMPLE works here too, so a take can be another track or the main mix. Quitting mid-take still closes the file properly. A STREAM that already has a short sample in memory records into that sample, as before.

**LOOPER's TAPE.** TAPE (row 2, K3) sets the longest a loop can be, from 1 second to 6 minutes (default 30 s). LENGTH is in bars at the tempo, from 1/64 up to 64 bars, or **FREE**: REC starts, and the next REC closes the loop at whatever length you played, like a classic looper, while the picture runs a tape counter. A LENGTH that would run past TAPE stops there and shows TAPE MAX, and a loaded file keeps its first TAPE seconds. A new loop is checked against the memory budget before it starts (6 minutes is 127 MB), and a long tape becomes real memory only as it's written, so starting one doesn't interrupt the sound; a FREE loop gives back the tape it didn't use.

## ERASE

**Hold ERASE and press the thing that should go.** While it's held, the screen says what that can be from here. SHIFT + − brings any of it back.

| ERASE + | Clears |
| --- | --- |
| PAD BANK, or SAMPLE | The whole track: sound, steps, effects, mix and tape |
| SEQ | Its steps |
| KNOB FX | Its effects |
| LOOP | What [capture](#steps--seq) remembers |
| MUTE | Its mix, back to normal |
| SAMPLE RECORD | Its tape |
| A pad on SOUND or EFFECTS | Every step that plays that drum or note. The rest of a chord stays |
| A pad in STEPS | That step. In VALUES, only the value |
| A pad in SCENES | That scene |
| A knob | That setting, back to where it started. In STEPS, every step's own value for it |
| − in STEPS | The last 16 steps |

There was no way to empty a track before this, and changing its sound left the old steps behind to play the new one. Keeping them is useful, so that still happens, but now it says so, and choosing EMPTY in the list of engines clears the track.

## Settings pages

Three pages hold the stock firmware's settings, and one is MAGPIE's own. Each is a list: the ENCODER or −/+ pick a line, K1 sets it directly, push or B3 steps it on, B2 steps it back, and B1, or the same buttons again, closes it. Every change is saved to `MAGPIE/settings.txt` on the card straight away and read back at start.

| Page | Opens with | Lines |
| --- | --- | --- |
| **MIDI CONFIG** | SHIFT + pad 8 | PORT, MIDI IN, TRACK 1–4 channels, NOTES OUT, SYNC IN, SYNC OUT, MIDI THRU, PROGRAM CHANGE, MIDI LEARN, FORGET LEARNED, KNOB TAKEOVER, FADER TAKEOVER |
| **INPUT CONFIG** | SHIFT + SAMPLE | INPUT (STEREO, LEFT, RIGHT, L+R MONO), GAIN (−12 to +24 dB), MONITOR 1–4 |
| **METRONOME** | SHIFT + TAP TEMPO | CLICK, LEVEL, COUNT-IN, REC LENGTH, STEMS, STEPS FOLLOW, NEW TRACKS, REC QUANTIZE |
| **TEXT AND TOUCH** | The MENU | TEXT SIZE (LARGE), PAD TOUCH (LIGHT, NORMAL, FIRM), SCREEN READER ([Accessibility](09-accessibility.md)) |

The click plays while the transport runs, with a higher tick on the bar. SD CARD ACCESS is in PROJECT, and says what it is: the stock app's job. You quit MAGPIE with SHIFT + STOP held for a second and use stock's.

## MIDI

The MPC Sample has MIDI IN and OUT on 3.5 mm TRS jacks (type A) and a MIDI port on USB-C. PORT picks the TRS jacks, USB, both, or any one port by its own name. The first two go by a guess from the name (Akai doesn't document which is which), so if TRS JACKS turns out to be the wrong one, you pick the right name from the same list. Ports can be plugged in and pulled out at any time; MAGPIE notices within two seconds.

**Channels.** Tracks 1–4 listen on channels 1–4 by default, each changeable. With MIDI IN set to ALL → FOCUS, any channel plays the focused track, like stock's "All".

**Notes in**, on a track's channel, play its engine the way the pads do, with velocity:

| Engine | Notes |
| --- | --- |
| STRIKE | 36–43 voices 1–8 (General MIDI's kick is 36), 44–51 the same voices accented |
| SAMPLER | The note as played; 60 is the sample's own pitch |
| LATTICE, WAVETABLE, SWARM | 60 is the root; one degree of the tuning per semitone, so a normal keyboard plays 19-EDO with no setup |
| STREAM, LOOPER | 36–51 are the 16 slices |
| SLICER, SHUFFLE, MOSAIC, CRUMBS | 36 up are the pieces, in the order they're on the pads |
| SAMPLER, STRETCH with CHOP | 36 up are the slices |

Notes in are recorded by SEQ RECORD like pads. **Pressure**, poly or channel, works like leaning on the pad (TOUCH), and how long a key is held counts too.

**Controllers.** The pitch wheel bends the whole track, 2 semitones each way, or 2 degrees of the tuning on LATTICE, WAVETABLE and SWARM. CC 1 (the mod wheel) rides the selected macro. **MIDI LEARN** ties any other controller to any setting: choose MIDI LEARN, turn the knob you want, then move the controller. FORGET LEARNED clears every tie. **Program change** cues scenes 1–128 when PROGRAM CHANGE is on.

**Notes out.** NOTES OUT sends what plays on each track's channel, mapped the same way as notes in, so a MAGPIE track can drive an outside synth or be recorded by a DAW. PLAYED sends what you play on the pads; ALL adds the sequencer, the arp and GEN. Notes that came in over MIDI aren't sent back out (that's what THRU is for), because a DAW would play them twice. Whatever went out is always let go: on STOP, or if you change the engine, the channel or NOTES OUT while a note is held.

**Sync.** SYNC IN and SYNC OUT are each OFF, MIDI CLOCK or MTC, as on stock.

| | Sends or follows |
| --- | --- |
| MIDI CLOCK | Tempo (24 ticks a beat), START, STOP, CONTINUE and song position |
| MTC | Transport and position. MTC carries no tempo, so you set the same BPM on both ends. Out is 30 fps; in follows 24, 25, 29.97 drop-frame and 30 |

Following isn't only matching the tempo: a tempo that's 0.1% off is a sixteenth late after a few minutes. So MAGPIE also compares positions, and closes a small gap by running up to 2% fast or slow, which never skips a step. If the source jumps, the song jumps with it. STOP on MAGPIE always wins, until the source starts again. With MTC the hour is ignored, because many DAWs start their songs at 01:00:00:00.

**MIDI THRU** copies what comes in to every port's OUT, the jacks' own included, but never back up USB to the computer it came from.

One thing the stock firmware has that MAGPIE doesn't yet: the 5 V SYNC OUT pulse, which I haven't found from Linux. The launcher writes what the unit's Linux shows to `launch.log`, so the first run on a unit should settle it. And the panel itself never appears as MIDI: it's a separate port named "Control Surface" that only MAGPIE reads.

## Global controls

| Function | Control |
| --- | --- |
| Tempo | TAP TEMPO, or hold it + turn ENCODER (SHIFT: tenths) |
| Play, continue, stop | PLAY, SHIFT + PLAY, STOP |
| Metronome and count-in | SHIFT + TAP TEMPO |
| Record the sequencer | SEQ RECORD |
| Keep what you just played, as steps | SEQ + LOOP |
| Press a track to its tape | LOOP, or B3 on RECORD |
| Record the main output | SHIFT + SEQ RECORD: starts at PLAY, saves two seconds after the music stops. MENU → STEMS writes [each track](#recording-a-song-and-stems) as well |
| Save the song without playing it | MENU → [EXPORT THE SONG](#exporting-without-the-sound) |
| Clear a track's steps | ERASE + SEQ |
| Record into a track | SAMPLE RECORD |
| The last 25 s of input | SHIFT + SAMPLE RECORD (RECALL) |
| A scene, from any screen | Hold SEQ, then a pad or turn |
| The track, from any screen | PAD BANK; hold it and turn the ENCODER, or tap pads 1–4, to pick one |
| Every SHIFT job, by name | SHIFT + ENCODER PUSH (MENU) |
| Undo / redo | SHIFT + − / + |
| Copy / paste | SHIFT + ERASE, then SHIFT + ERASE on the target |
| Clear or reset | Hold ERASE + a pad, a knob or the ENCODER's push |
| All sound off | STOP when it's already stopped |
| Switch off | POWER, then POWER again or push. MENU → SWITCH OFF does the same |
| Quit to the stock app | Hold SHIFT + STOP for a second, or MENU → BACK TO AKAI'S OS |

### Recording a song, and stems

SHIFT + SEQ RECORD (or MENU → RECORD THE SONG) writes the main output to `MAGPIE/samples/SONG-1.wav` while you play. With **STEMS** on, in the MENU or on the METRONOME page, it also writes `SONG-1-TRACK1.wav` to `-TRACK4.wav`. A track that made no sound gets no file.

There are two kinds of stem, because there are two things people do with them:

| STEMS | What's in them | For |
| --- | --- | --- |
| **FINISHED** | Everything, including the mix's own EQ, OTT and compressor | Put all four at zero and you have the mix, exactly. Good for a remix, or for a set |
| **PLAIN** | Each track after its effects, pan and level, and nothing from the mix | Mixing again on a computer, with your own compressor |

FINISHED takes a little explaining. A compressor listens to the whole mix at once, so you can't run a copy of it on each track: each copy would hear something different, and the four wouldn't add up. So the mix does its work once, MAGPIE keeps note of exactly how much it turned things up and down at every moment, and does the same to each track.

The stems are 32-bit float files. One loud track by itself can go over what a 24-bit file can hold even when the mix doesn't, and in a float file nothing is lost.

A recording can be as long as eight minutes. When it gets there, it's saved and the song plays on. For anything longer, export it.

### Exporting without the sound

**MENU → EXPORT THE SONG** writes the same files without playing them. Choose **MIX AND FINISHED STEMS**, **MIX AND PLAIN STEMS** or **JUST THE MIX**. If there's no [SONG](#scenes--seq-seq), it exports the scene you're on, once round.

![EXPORT: finished stems, plain stems, or just the mix](img/cut-export.png)

![A bar across the screen as the song is written](img/cut-exporting.png)

It works on a copy of the song, on an engine you don't hear, so you can carry on playing and even change things while it goes. What you change isn't in the file. When your hands are still you see the bar, and while you're playing it's just a number in the corner. Choose EXPORT THE SONG again to stop it.

MAIN VOLUME isn't in the file, because that's for your headphones. There's no eight-minute limit either: it goes straight to the card.

### Sound to file

**MENU → SOUND TO FILE** turns a track's synth, with its effects, into one sampled instrument. A sound with a heavy chain can take up a third of the DSP. As a file it's far lighter, so you can use it again and still have room.

It plays the sound at eleven pitches on a second engine you don't hear, while everything else goes on, then writes two files: a recording in `MAGPIE/samples/SOUNDS`, and a short [text file](13-modules.md#a-synth-that-brings-its-own-sample) in `MAGPIE/modules` that plays it. It's called LATTICE-1 or whatever comes next, and it's at the end of the list of engines. The track you made it from isn't touched.

It's a recording, so some things stay as they were: what the modulators were doing, how leaning changed the sound, and an echo in time with the song it came from. A note lasts six seconds at most. Drums go to tape and then [to a kit](#tape-to-kit) instead.

### Keeping your work

**Names.** SAVE AS NEW in PROJECT asks for one: turn for the letter, push for the next, B3 when it's done. B2 renames the project you're on in the list, and your own presets the same way.

**Autosave.** About once a minute, if anything has changed and your hands are still, MAGPIE saves the whole project beside your own. If the battery runs out, the next start says **IT STOPPED EARLY** and offers to carry on where you were. Either way it's in PROJECT as **RECOVERED**. It never writes over a project you saved.

![RECOVER, IT STOPPED EARLY: CARRY ON WHERE YOU WERE, or START FRESH](img/kit-recover.png)

**POWER.** Pressing it asks first. Press it again, or push, and MAGPIE keeps your session and switches the unit off. If anything ever freezes, holding POWER until the unit goes dark still works.

![SWITCH OFF?: SWITCH OFF, session kept, or CARRY ON PLAYING](img/kit-power.png)

**Saving never stops the music.** Each part of a project is copied in a moment and written to the card afterwards, so you can save in the middle of a song.

**Leaving never loses anything.** Holding SHIFT + STOP says what's about to happen, and MAGPIE keeps what you were doing as **LAST-SESSION** in PROJECT (and the time before that as LAST-SESSION-2) before Akai's app starts again. If you only looked around, it leaves those as they were. A tap of SHIFT + STOP does nothing. If MAGPIE ever stops answering for a minute, it leaves by itself, so the unit is never stuck. Nothing about the stock app is changed: its own buttons, settings and projects are as you left them.
