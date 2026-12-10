# 04 · Navigation

CHISEL has the S-4's five views, plus Keys and Step because the MPC has pads to play. Each view sits on the mode button whose printed label fits it best, and pressing a view's button again always takes you back to Track view.

```mermaid
flowchart LR
  TR(["TRACK<br/>SAMPLE"])
  TR -- SEQ --> SC["SCENE<br/>128 scenes"]
  TR -- PAD FX --> PF["PERFORM<br/>pressure macros"]
  TR -- KNOB FX --> MD["MOD<br/>4 groups × 4"]
  TR -- MUTE --> MX["MIX<br/>4 strips + main"]
  TR -- 16 LEVELS --> KY["KEYS<br/>play the source"]
  SC -- SHIFT + SEQ --> ST["STEP<br/>STRIKE · LATTICE"]
  TR -- SHIFT + PAD 16 --> PJ["PROJECT<br/>+ CONFIG"]
```

## The parameter page

Every S-4 device page has 8 parameters in 2 rows of 4. CHISEL keeps that page and maps it onto four controls in a row:

| Control | Job |
| --- | --- |
| **K1, K2, K3** | Columns 1, 2, 3 of the active row |
| **ENCODER** (turn) | Column 4 of the active row |
| **ENCODER** (push) | Select in lists. On a sample engine in Track view, **ZOOM** its picture (x1, x2, x4, x8, x16). In Step view, the LOCK latch |
| **− / +** | Move the active row up or down |
| **SHIFT + turn** | Fine adjust |
| **ERASE + turn** | Reset that parameter |
| **B1 PAGE** | Flip between page 1 and page 2 (tapping the device pad again does the same, as on the S-4) |
| **B2 MOVE** | While on, −/+ move the focused effect earlier or later in the lane instead of switching rows |
| **B3 DEVICES** | Device list for the focused lane position (the S-4's CTRL + device). −/+ move through it, B3 again loads, B1 backs out |

**SHIFT + pad always does what's printed under the pad, in every view.** That's why nothing here uses SHIFT + a pad for a view-specific job. View-specific jobs go on B1–B3 instead, whose labels change on screen.

The active row is drawn inverted on screen, so it's always clear which four parameters the controls reach. Tapping a device pad again flips to its other page, exactly like tapping a device button again on the S-4.

**Why −/+ and not the B buttons for rows?** Akai's guide says −/+ "move down/up a list," and a page is a two-item list of rows. The B buttons keep Akai's meaning, "cycle pages or enable functions," so the printed labels stay honest.

### Knob takeover: Catch

K1–K3 are absolute pots, so after a row, page or view change they're almost never sitting where the value is. CHISEL uses **Catch**, the same way in every view: turning a knob does nothing until it reaches the value (or passes it), and from then on the value follows the knob exactly. Nothing ever jumps.

While a knob hasn't caught its value yet, a small hollow marker on that value's bar shows where the knob physically is, and the screen says which way to turn: `K1 · TURN DOWN TO CATCH`. SHIFT + turn nudges a value finely from wherever it is; afterwards the knob catches it again. The ENCODER is endless, so column 4 never needs catching.

I started with a "scaled" takeover that moved the value partway toward the knob on every turn. On a real unit that felt like the knobs had a mind of their own, and only Track view used it, so the other views jumped. Catch is one predictable rule everywhere.

```
on knob move (pos, lastPos):
  delta = pos - lastPos
  if locked: value = pos
  else:
    room  = (delta > 0) ? (1 - lastPos) : lastPos   # knob travel left
    span  = (delta > 0) ? (1 - value)   : value     # value travel left
    value = value + delta * (span / max(room, ε))
    if |value - pos| < 0.01: locked = true
```

### The fader

The FADER has a job in every view, picked so it does the thing your hands want next in that view:

| View | FADER |
| --- | --- |
| TRACK | Level of the focused track |
| SCENE | **Morph.** Bottom is the playing scene, top is the cued scene. Parameter values crossfade between them, and at the top the cued scene takes over |
| PERFORM | The selected macro's amount |
| MOD | Depth of the selected modulator; with a SEQ modulator's STEPS open, the selected step's value |
| MIX | Main output level (the four track levels are already on K1–K3 + ENCODER) |
| KEYS | APX on the focused track's source, so you can play the glitch by hand while the other hand plays pads |
| STEP | Velocity of the selected step |
| PROJECT, SAMPLES | Scrolls the list, top to bottom |

Why per view and not one fixed job? A level fader is redundant in MIX and idle in SCENE, and KEYS and STEP leave one hand free for exactly one continuous control. If you'd rather have one job everywhere, **SHIFT + pad 9 (FADER)** pins it to a target (track level, a device's WET, main level or a macro) in every view, and the status bar shows `FDR PIN` until you press it again.

The fader doesn't move when the view changes, so its new target uses the same Catch as the knobs: move it to the value first, and the screen says which way (`FADER · PUSH UP TO CATCH`). SCENE's morph and the list scrolling in Project and Samples follow the fader straight away.

## Help

**Tap SHIFT on its own** (press and release without touching anything else) to turn on HELP. Tap it again to leave.

While HELP is on, nothing acts. Every control explains itself instead: press a button, pad, knob, −/+ or move the fader, and the screen shows what it does in the current view. View buttons explain the view they open without leaving the one you're in.

The screen shows a line drawing of the panel. Controls that have a job in the current view are outlined, the ones that don't are faint, and the last control you pressed is filled. Its name and its job here sit underneath, for example `K2 · RATE: how often grains spawn`.

Why SHIFT, and why a tap:

- SHIFT alone does nothing otherwise, so a lone tap is free. Holding SHIFT with another control still does the printed shift job, so nothing collides.
- It's a toggle, not a hold, so it needs no timing and no second hand (see [Accessibility](09-accessibility.md)).
- It works in every view, so it's always the same answer to "what does this do?"

## Views

### TRACK · SAMPLE

The home view: device pages for the focused track. Select a track on the top pad row, open a device from the lane on the middle rows, play its actions on the bottom row. SHIFT + SAMPLE (INPUT CONFIG) sets the track's audio input.

**Zoom.** On STREAM, LOOPER, SAMPLER and STRETCH, ENCODER PUSH zooms the picture: x2, x4, x8, x16, then back to the whole sample. SAMPLER zooms around its START, so you can set it precisely; the others follow the playhead. A bar above the picture shows where the zoomed window sits in the whole sample, and the status bar says ZOOM x4.

**The lane.** Pads 9–12 then 5–7 show the track's lane in order, so the pads read like the signal flow. Pad 8 is TEMP.

| To | Do |
| --- | --- |
| Open a device | Tap its pad; tap again for page 2 |
| Add an effect | Select the device it should follow, tap a **+ ADD** pad (shown while there's room), pick from the list, B3 to load. It lands straight after the device you had selected, so select the source to put an EQ ahead of GRAINS |
| Move an effect | Hold its pad and press − or +. Or, one-handed: B2 MOVE on, then −/+ |
| Remove an insert | ERASE + its pad |
| Bypass a core effect | ERASE + its pad (core effects bypass instead of leaving; ERASE again turns it back on) |
| Copy a device or lane | SHIFT + ERASE (COPY is printed under ERASE); SHIFT + ERASE again on the target pastes |

The device list shows each choice's DSP cost and the project total, and greys out anything that won't fit. See [Architecture](03-architecture.md#the-lane) for the lane rules.

### SCENE · SEQ

Pads 1–16 are scenes, and PAD BANK A–H pages through them, so 8 × 16 = the S-4's 128 scenes.

- Tap a pad to launch that scene at the next quantize point. Set quantize with SHIFT + PAD 10 (REC QUANTIZE).
- Tap the playing scene again to retrigger it.
- **−/+** cue the previous or next scene.
- **B1 CHAIN**: while it's on, tapped pads join or leave the chain.
- **B2 LOCK**: while it's on, tapped pads lock or unlock. **B3 RANDOM** jumps to a random stored scene.
- ERASE + pad clears a scene.
- The knobs set QUANTIZE, CHANCE, RULE (NEXT / PREV / WALK / RANDOM), and the ENCODER picks the scene.
- SHIFT + PAD 12 (SONG) lists the chain.

### PERFORM · PAD FX

The S-4's 8 slider macros and 4 action macros, all pressure-driven. Akai's own Pad FX already works this way (press harder for more effect, B1 to latch), so the label is an exact fit.

- Pads 5–12 are macros 1–8; pressure sets the value and release springs it back.
- **B1 LATCH** holds a macro at its current amount.
- **B2 MAP**: hold it and turn any parameter to map it to the selected macro.
- **B3 UNMAP** clears a mapping.
- The knobs reach macros 1–4 (row 1) or 5–8 (row 2); −/+ switches rows, as on any page.
- The bottom row holds the 4 action macros (△ □ ⬡ ○); the top row holds the 4 Perform modulators.

### MOD · KNOB FX

Akai's Knob FX means "the knobs drive an effect", which is the S-4's MOD idea. Tap KNOB FX to see the modulators. To map one:

1. Hold KNOB FX, or press B1 MAP to latch mapping mode for one-handed use.
2. Tap a modulator pad (△ □ ⬡ ○, bottom row).
3. Open any device page with its pad (the grid switches to the Track layout while you're mapping) and turn a knob. The direction sets the sign.
4. Release KNOB FX, or press B1 again.

B2 toggles a mapping between bipolar and unipolar. B3 (or SHIFT + KNOB FX, FX SELECT) picks the modulator type: WAVE, RANDOM, FOLLOW, ADSR or SEQ.

**SEQ** is a step sequencer as a modulator: 16 values played in order at RATE, locked to the transport from PLAY, with its own LENGTH (1–16) and GLIDE, mapped to anything like the other types. Pick it with pad 13, then B2 STEPS opens its values on the pads: hit a pad and how hard you hit it is that step's value. K1 fine-tunes the selected value, K2 sets the length, K3 the glide, and the fader sets the selected value too. SHIFT + B2 unmaps a SEQ modulator, since B2 is STEPS there. It runs on its own clock, so a 5-step SEQ over a 16-step pattern drifts against it on purpose.

### MIX · MUTE

Columns are tracks, the one grid that reads that way, because a mixer reads in channel strips.

- Page 1: K1, K2, K3 and the ENCODER are **LEVEL 1–4**, one control per track. −/+ switches to **FILTER 1–4** (DJ filter).
- Page 2: **PAN 1–4**, then COMPRESS and MAIN.
- **B3 ROUTE**: the focused track's sends to the other tracks, the S-4's track routing.
- Pads: select, launch (play/stop with tails ringing out, as on the S-4), mute, input monitor.
- SHIFT + MUTE (UNMUTE ALL) clears every mute.

### KEYS · 16 LEVELS

Plays the focused track's source from the pads. What the pads mean depends on the source:

| Source | Pads |
| --- | --- |
| LATTICE | 16 consecutive degrees of the active tuning table, from ROOT. PAD BANK moves one period. |
| SAMPLER | 16 scale degrees. SHIFT + 16 LEVELS (TYPE) picks the scale. |
| STRIKE | Pads 1–8 play voices 1–8; pads 9–16 play them accented. |
| STREAM, LOOPER, STRETCH | 16 slices (CHOP). |

Poly aftertouch is per voice and defaults to **APX** on STRIKE and LATTICE.

**ARP.** NOTE REPEAT turns on the focused track's arpeggiator, and B3 opens its page. Out of the box it's the plain note repeat (every held note, every 1/16), so it does what the button says, and from there it goes as far as you want:

| Row | K1 | K2 | K3 | ENCODER |
| --- | --- | --- | --- | --- |
| 1 | MODE: UP, DOWN, UP/DN, ORDER, RANDOM, WALK, CONVRG, DIVRG, CHORD | RATE: 1/32 to 1/1, triplets included | OCTAVES 1–4 (in the track's tuning) | LATCH |
| 2 | GATE 5–200% | CHORD on every note (5TH, OCT, MAJ, MIN, SUS, 7THS) | REPEAT each note 1–8 times | HUMAN: loose velocity and timing |
| 3 | HITS | STEPS (1–32) | ROTATE | MUTATE |
| 4 | PROB per step | RANDOM: another held note | JUMP: an octave either way | LOOP: OFF, 2–32 steps |

Row 3 is a Euclidean rhythm: HITS spread as evenly as they go over STEPS, turned by ROTATE, and drawn on the screen with the playing step outlined. MUTATE flips a step now and then at the top of the pattern, so the rhythm drifts. Row 4 is where it gets generative. LOOP replays the same random choices every N steps, so a phrase you like repeats instead of dissolving, and turning LOOP off lets it wander again.

The arp takes whatever the track is holding: pads in Keys, and notes from the sequencer. A sequenced chord with the arp on is a pattern of its own. On **STRIKE** it arpeggiates the held voices: RANDOM can pick any of the eight voices, JUMP accents, and CHORD stacks other held voices. SHIFT + NOTE REPEAT (TRIPLET) swaps the rate between straight and triplet. It runs on the song's clock while playing and on its own clock when stopped, so you can play it without starting the transport. Live recording records the keys you play, not the arp's notes.

### STEP · SHIFT + SEQ

STEP EDIT is printed on the SEQ button, so Step lives there. This is a CHISEL addition, because the S-4 has no step sequencer of its own. I built it the way I'd want one on a sampler this small: every track gets a pattern, every step can carry its own settings, and any knob in the lane can be locked per step.

**What's sequenced.** STRIKE (a row per voice; B1 picks the voice), SAMPLER, STRETCH (steps retrigger it), LATTICE, WAVETABLE and SWARM. STREAM and LOOPER run on their own clock, so their Step view says so and takes no steps. They're the free-running layer under everything else.

**Patterns.** Up to 64 steps per track; the pads hold 16 at a time and PAD BANK pages through them. The screen shows more than the pads: for a synth track, all four pages at once (rows 1, 17, 33, 49), and for STRIKE, all eight voices of the current page as a drum grid, with the playing step outlined down every row. **ROWS** (B1 on a synth track, SHIFT + B1 on STRIKE) trades that for fewer, larger rows: all, 4, 2 or 1, always keeping the row you're editing in view. At 4 or fewer, STRIKE's rows are labelled with their voices. Each track has its own LENGTH, SPEED (1/4X to 2X) and SWING, so tracks can run in different lengths and polymeter falls out naturally. SHIFT + PAD 2 / 3 still halve or double the length.

**Steps.** Tap a pad to toggle a step. The ENCODER moves the selection, and K1–K3 set the selected step on four knob rows (−/+ moves between them):

| Row | K1 | K2 | K3 |
| --- | --- | --- | --- |
| 1 | NOTE (a tuning degree, or a note for SAMPLER) | VEL | GATE (1/8 of a step to 16 steps) |
| 2 | PROB (0–100%) | COND | MICRO (±12/24 of a step) |
| 3 | RATCHET (1–8 hits) | CHORD | ACCENT |
| 4 | LENGTH | SPEED | SWING |

COND plays a step only on some passes: FILL, !FILL, FIRST, !FIRST, or A:B (pass A of every B, from 1:2 to 4:4). B3 FILL turns fill on for every track, and STRIKE's FILL pad does too. CHORD stacks up to three more notes on a step (5TH, OCT, MAJ, MIN, SUS2, SUS4, MAJ7, MIN7, DOM7), scaled to the track's tuning so a fifth stays close to a fifth in 19- or 31-EDO.

**Parameter locks.** Hold a step and turn any knob: that value is locked on that step, for whichever lane device is focused. The ENCODER picks the device while you hold (the source or any effect), −/+ its row and B1 its page; a locked parameter shows `*` after its label. Up to 8 locks per step. A step with locks and no note is a trigless lock: it changes the sound without playing anything. Locks hold until the track's next step that plays. ERASE + a knob while holding removes that lock. On STRIKE, locks on a voice's own parameters lock that voice only. ENCODER PUSH is the latch: it opens the same LOCK page on the selected step without holding anything, a pad moves it to another step, and ENCODER PUSH again closes it.

**Live recording.** SEQ RECORD arms recording. While playing, pads in Keys view write notes to the nearest step, notes played inside the same step become a chord, and how long you hold sets the gate. Turning knobs in Track view writes locks on the step that's playing (motion recording). SHIFT + SEQ RECORD records the main output instead.

The fader sets the selected step's velocity.

**GEN.** B2 opens GEN, the track's algorithmic sequencer, and B2 again closes it. (Accenting the next step moved to SHIFT + B2.) It's my take on how the Torso T-1 works: instead of placing steps, I set rules, and every step of the track asks the rules whether it plays and what. Six knob rows, −/+ between them, K1–K3 and the ENCODER on each:

| Row | K1 | K2 | K3 | ENCODER |
| --- | --- | --- | --- | --- |
| 1 | MODE | STEPS | PULSES | ROTATE |
| 2 | ROOT | CHORD | HARMONY | VOICING |
| 3 | STYLE | MELODY | PHRASE | RANGE |
| 4 | REPEATS | TIME | OFFSET | PACE |
| 5 | VELO | ACCENT | SUSTAIN | TIMING |
| 6 | CHANCE | RANDOM | MUTATE | LOOP |

Row 1 is the rhythm: PULSES spread as evenly as they'll go over STEPS (a Euclidean rhythm, up to 32 steps), turned by ROTATE. Row 2 is the harmony: a chord on ROOT, in the track's own tuning, that moves through a progression one cycle at a time (STAY, I-IV, I-V, POP, MINOR, MIXO, 2-5-1, 4THS), with VOICING for inversions. Row 3 turns chord tones into a line: STYLE plays the whole CHORD, a single LINE, UP or DOWN through the chord, or BASS (the root below, a line above); MELODY is how often the line moves at all, PHRASE its shape (UP, DOWN, ARCH, VALLEY, ZIGZAG, PEDAL, WALK, RANDOM) and RANGE how many octaves it covers, negative to go downward. Row 4 is note repeats: how many, how far apart (TIME), how far each one steps in pitch (OFFSET), and PACE to speed them up or slow them down. Row 5 is the groove, with ACCENT on the downbeats and TIMING as a loose, late feel. Row 6 is chance: CHANCE drops pulses, RANDOM swaps in random chord tones, MUTATE nudges and flips the rhythm a little each cycle, and LOOP repeats everything every 1–16 cycles so a happy accident keeps coming back.

It's deterministic. Every choice is a hash of the step and the seed, so the screen can draw the cycle that's coming and the same settings always give the same sequence. B3 **NEW** picks a new seed: same rules, a different sequence.

**MODE** combines GEN with the steps I placed by hand, as a boolean, one step at a time. B1 steps through it, and the step grid draws GEN's pulses faintly behind my steps when they'd add notes:

| MODE | What plays |
| --- | --- |
| OFF | My steps only |
| JOIN | Either; where both would play, my step wins |
| REPLACE | GEN only |
| AND | My steps, but only on GEN's pulses |
| XOR | Either, never both: a pulse silences a step and a step silences a pulse |
| MASK | My steps, except on GEN's pulses |

AND and MASK don't add notes. They use GEN's rhythm as a gate on mine, which is a quick way to thin out a busy pattern or carve holes in it.

**GEN locks.** Hold a step on the GEN page and turn a knob: that GEN setting is locked on that step, like any other lock, so one step can use a different chord, more repeats or another PHRASE. Locked settings show `*`. They count toward the step's 8 locks, and they stay on their step when effects move around in the lane.

GEN plays on SAMPLER around middle C, on the synths in degrees of their tuning, and on STRIKE across the eight voices (ACCENT over 50% plays the accented voices on strong beats). It feeds the arp like the sequencer does, and its settings are saved with the project.

**PRINT.** SHIFT + B3 on the GEN page (the label changes to PRINT while SHIFT is held) writes what GEN and my steps play together into plain steps, and turns GEN off. It prints the pass that's playing, or the first pass when stopped, so what I hear is what I keep. Each step is worked out the way the sequencer does it: its GEN locks first, then MODE. Steps MODE silenced are cleared, and their locks go with them unless GEN plays there. GEN's notes become the step's note and chord (up to four notes, kept exactly, even off the chord list), or STRIKE voices with their accents, along with its velocity, gate and TIMING as micro-timing. Repeats that all fit inside the step become a ratchet; longer ones are written onto the later steps they land on, with their OFFSET, as long as those steps are free. The GEN locks are folded in and removed.

Because GEN changes from cycle to cycle and a print keeps one pass, I set LENGTH first if I want more of it: a 64-step pattern catches four cycles of a 16-step GEN, and its harmony moving. SHIFT + − undoes a print, and SHIFT + + redoes it.

### RESAMPLE · SHIFT + PAD 11

A LOOPER or STREAM normally records the audio input. SHIFT + pad 11 on a LOOPER or STREAM track steps its record source through **INPUT, the other three tracks, and MAIN**, and the picture shows it at the top right (`FROM T2`, red while recording). Then SAMPLE RECORD records as usual.

A track is taken after its effects and before its fader, so you can mute the track you're resampling and still record it. MAIN is the finished mix. Tracks rendered later in the period, and MAIN, arrive one period (2.9 ms) late, which is too short to hear as a flam in a loop. A track can't record itself.

### PROJECT · SHIFT + PAD 16

New, save, load, and CONFIG (audio, MIDI, meter, scene, perform, misc), as on the S-4.

### SAMPLES · SAMPLE SELECT

SAMPLE SELECT lists the WAVs in `CHISEL/samples/` on the card (16, 24 or 32-bit, or float; mono or stereo; any sample rate) and loads the one you pick into the focused STREAM, LOOPER, SAMPLER or STRETCH. The fader scrolls the list.

**Memory, not the card.** Samples are read into memory once and played from there. An SD card can stall for tens of milliseconds, which is an audible dropout in a 2.9 ms audio period, and everything CHISEL does jumps around a sample (STRETCH's grains, LOOPER's ROTATE, SAMPLER voices starting anywhere, reverse). Sound keeps playing while a file is read; only the final hand-over waits for the audio thread.

**One copy.** A loaded sample is shared: projects, copy and paste, undo and other tracks all point at the same audio, and engines play it in place. The only time it's copied is the moment you start recording or overdubbing into it on STREAM or LOOPER, so the shared sample never changes underneath anything else.

**A memory budget.** All the samples in memory together get 1 GB of the unit's 2 GB (it has no swap, so running out would end CHISEL, not slow it down). A load that won't fit says what it needs and what's free, and the status after every load says how much is left.

**Long files on STREAM play from the card.** On STREAM, a file longer than 60 seconds isn't loaded: a reader thread decodes it a few seconds ahead of the playhead and loops the region itself, so an hour-long recording costs a few hundred KB. The picture shows FROM CARD and the file's overview. Because the audio isn't in memory, a card stream plays forward only: REVERSE and recording are off, ZOOM shows the whole file, and FREEZE holds the last quarter beat played. Moving START jumps there with a moment's silence while the reader catches up. Load a file under a minute (or trim it) to get everything back; on the other engines, long files load into memory when they fit the budget.

**STREAM records to the card.** On an empty STREAM, or one playing a file from the card, REC records a **take** straight to the card: `CHISEL/samples/TAKE-T3-001.wav` and on, 24-bit stereo, as long as you like (a WAV tops out at 4 GB, about 4½ hours). The audio thread only copies into a buffer; another thread writes the file, so a slow card drops frames rather than stalling the sound. The picture shows the take's level scrolling in and a tape counter, in red. REC again finishes the file and it plays straight away: from memory if it's under a minute, from the card if it's longer. RESAMPLE works here too, so a take can be another track or the main mix. Quitting mid-take still closes the file properly. A STREAM that already has a short sample in memory records into that sample, as before.

**LOOPER's TAPE.** TAPE (row 2, K3) sets the longest a loop can be, from 1 second to 6 minutes (default 30 s). LENGTH is in bars at the tempo, from 1/64 up to 64 bars, or **FREE**: REC starts, and the next REC closes the loop at whatever length you played, like a classic looper, while the picture runs a tape counter. A LENGTH that would run past TAPE stops there and shows TAPE MAX, and a loaded file keeps its first TAPE seconds. A new loop is checked against the memory budget before it starts (6 minutes is 127 MB), and a long tape becomes real memory only as it's written, so starting one doesn't interrupt the sound; a FREE loop gives back the tape it didn't use.

## Global functions

| Function | Control |
| --- | --- |
| Tempo | TAP TEMPO, or hold it + turn ENCODER |
| Play / stop all | PLAY, STOP |
| Record the sequencer (notes and knob moves) | SEQ RECORD |
| Main recording | SHIFT + SEQ RECORD |
| Record into LOOPER or STREAM | SAMPLE RECORD |
| Record another track or the main mix into it | SHIFT + pad 11 (RESAMPLE) picks the source: INPUT, TRACK 1–4 or MAIN. Then SAMPLE RECORD as usual |
| Grab last 25 s of input | SHIFT + SAMPLE RECORD (RECALL) |
| Undo / redo | SHIFT + − / + |
| Temporary changes | TEMP pad: tap to start, tap again to go back. Hold it + turn ENCODER for TEMP FADE (now, 1 beat up to 8 bars) |
| Copy / paste | SHIFT + ERASE copies (COPY is printed under ERASE); SHIFT + ERASE on the target pastes |
| Clear | hold ERASE + target |
| Help | tap SHIFT alone; tap again to leave |
| Pin the fader | SHIFT + pad 9 (FADER) |
