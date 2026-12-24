# 16 · A whole track, start to finish

I wanted to know if MAGPIE works as an instrument, not as a list of features. So I started from an empty project and made a song: drums, bass, lead and pads, one per track, with sequencing, modulation, EQ, tape, grains, scenes, GEN and the arp. Every press is here, in order, and every screen is what I saw.

Here's where it ends up. The beat for four bars, a breakdown for four, the beat again with more on top, and a short ending:

[Listen: the whole song, 38 seconds](audio/track-whole-song.mp3)

It also turned up a lot of things that were wrong. They're fixed, and [listed at the end](#what-i-found-on-the-way).

> **How this was made.** I played it in the simulator, which runs the same code as the unit, with real press lengths and knobs that move a click at a time. The sound is the firmware's own output with nothing added. `make journey` plays it all again and remakes these pictures and recordings, so if I break the path from a sound to a song, I find out.

The shape of it is the same on every track: **SOUND** to pick and shape it, **STEPS** to write it, **EFFECTS** to place it. That's SAMPLE, SEQ and KNOB FX. After that it's **tape** to keep it and free the track, and **scenes** to make it a song.

## 1. A clean project

**Hold ERASE and press SEQ** to clear the starting beat. Then **hold TAP TEMPO and turn the ENCODER** to 96.

![SOUND on track 1, STRIKE, with a message saying track 1's steps were cleared and SHIFT and minus undoes it](img/track-clean.png)

I start with a drum synth on track 1 and three empty tracks. Empty tracks cost nothing, so I add sounds as I need them.

## 2. Drums, on STRIKE

**B3, then KITS.** The list begins with what a sound is *for*, because I know I want drums before I know which engine makes them. Turning plays each one, and pushing the ENCODER keeps it. I took HIP HOP KIT.

![The list of kits with HIP HOP KIT highlighted](img/track-kits.png)

**Hit pad 1** for the kick, then **SEQ**. Now the pads are sixteen steps, and a tap adds the drum I hit last. Kick on 1, 8 and 11.

To change drum I don't leave the page: **hold SAMPLE and hit another**. Snare on 5 and 13. Closed hat on every odd step.

![STEPS with a row for each drum: three kicks, two snares and eight hats](img/track-hats.png)

The six knobs are still the drum's own sound. That's on purpose: I shape it while it's in the pattern, and don't have to keep going back.

### Make it breathe

Eight hats at the same volume sound like a sewing machine. **B3 twice** gives VALUES, one setting drawn across all the steps. It opens on velocity. I tapped every second hat and turned K2 down.

![VALUES for velocity: eight bars, every second one much shorter](img/track-hat-velocity.png)

### One step that's different

**Hold step 11 and turn K3.** Only that kick drops, by five semitones. The title says STEP 11, the setting gets a star, and a line under the grid shows the tuning on every step, so I can see where the odd one is later.

![Step 11 held, with TUNE at minus 5 and a line below the grid that dips on step 11](img/track-one-kick.png)

### An EQ for each drum

**SAMPLE**, then **B2** until it says EQ. Every sound has this page, and on STRIKE it's the drum I hit last that I'm changing.

The kick gets 3 dB more at the bottom and loses 6 around 440 Hz, which is where it sounded like a cardboard box.

![The kick's EQ: raised at the bottom, with a dip around 440 Hz](img/track-kick-eq.png)

Then I hit the hat, and the same knobs are the hat's. LOW CUT up to about 400 Hz takes out the thump it doesn't need, so the kick has that space to itself.

![The hat's EQ, with everything below 400 Hz cut](img/track-hat-eq.png)

These are settings like any other, so they can be different on one step, or move with a modulator.

[Listen: the drums](audio/track-drums.mp3)

### Press it to tape, and play over it

This is what makes four tracks enough. **PLAY**, let it go round, and press **LOOP twice**. The bar I heard goes onto the track's tape. It keeps playing, and the steps come off the engine, so the engine's free again.

![The tape on track 1: one bar, one layer, with the drums drawn along it](img/track-pressed.png)

I didn't have to arm anything first. MAGPIE always keeps the last 32 seconds, so I press when I've heard something I like.

Now the same track can be another sound. **B3, KITS,** HAND DRUMS, and a few congas and a shaker in the steps, with the first beat playing underneath.

![STEPS with only the hand drums in it: four toms and three percussion hits](img/track-layer.png)

**LOOP, LOOP** again, and that's layer 2. Two drum kits, one track. If I don't like it, **B2 LIFT** takes the last layer off and gives me its steps back.

![The tape with two layers](img/track-tape.png)

[Listen: two kits on one tape](audio/track-tape.mp3)

## 3. Bass, on WAVETABLE

**PAD BANK** goes to track 2. It's empty and says so. **SAMPLE**, tap any pad, **BASSES**, and I took SYNTH BASS.

![The list of basses with SYNTH BASS highlighted, and the engine that makes each one on the right](img/track-basses.png)

### Pick a key, once

**16 LEVELS** makes the pads a scale. K1 to F, K2 to LYDIAN: a major scale with its fourth raised, which is the note that makes it float.

![16 LEVELS with ROOT at F and SCALE at LYDIAN, spelled out as 1 2 3 sharp 4 5 6 7](img/track-lydian.png)

Then **SHIFT + B3**, ALL TRACKS. Every synth is in F Lydian now, and so is every synth I add later. I can't hit a wrong note on the next two tracks, which is most of why this went quickly.

### Write it a note at a time

**SEQ, then SEQ RECORD** with the sequencer stopped. The pads play notes, and each one goes into the current step when I let go. Turning the ENCODER while I hold a note makes it longer. Turning it with nothing held leaves a gap.

![Seven bass notes in the steps, with lines showing how long each one lasts](img/track-bass-written.png)

Slow and stopped is how I write a bass line. If you'd rather play it in, press PLAY first and it records in time.

### Make it move

**SAMPLE** to go back to the sound, then **SHIFT + B2** for MAP. While MAP is on, turning a knob doesn't set it, it says how far the modulator should move it. I turned K2, POS A, which is where in the wavetable the sound comes from. **B3** opens the modulator, and I set RATE to 1/2 so it takes half a bar to go round.

![The modulator: a sine wave at a rate of one half, with SOUND POS A plus 87 as the thing it moves](img/track-set-up.png)

Back on SOUND there's a small triangle on POS A. That's how I know something's moving it when I come back tomorrow.

### Dirt

**KNOB FX.** The strip across the top is the chain, in order. The ENCODER picks an effect and **B3 turns it on**. I went one further: on DRIVE, **SHIFT + B3** lists its presets, and turning plays each one, off or on. BASS GRIT drives the low end and leaves some of the clean bass in.

![The presets for DRIVE, with BASS GRIT highlighted](img/track-drive-presets.png)

![EFFECTS with DRIVE selected and on, and its curve drawn below the chain](img/track-drive-on.png)

[Listen: drums and bass](audio/track-bass.mp3)

## 4. Lead, on WAVETABLE

Track 3, **LEADS**, SQUARE LEAD. It's already in F Lydian.

I wanted a longer phrase than one bar, so in STEPS I pressed **+** (it asks), and **+** again for 32 steps. The second row is bar two.

![Two rows of sixteen steps, starting at 1 and 17, with the lead's notes in them](img/track-lead-steps.png)

### Sequence the sound, not only the notes

This is the part I use MAGPIE for. In **VALUES**, B1 and B2 (or K1) go through everything a step can hold: every setting of the sound and of each effect. On POS A I gave four notes their own value, and the rest follow K3. The tone changes note by note, like a line of filter moves drawn by hand.

![VALUES for POS A: four bars of different heights, and a thin line where steps follow the rest](img/track-lead-drawn.png)

### An echo on one note

**KNOB FX**, to ECHO, and its DOTTED PING preset: repeats that bounce left and right between the beats. Then back to STEPS, **hold step 12 and hold SHIFT with K2**: FEEDBACK goes to 80 for that note only. It repeats into the gap before bar two, and the others stay dry enough to hear.

![Step 12 held, with FEEDBACK at 80 and a line below the grid that jumps up on step 12](img/track-echo-one-step.png)

[Listen: with the lead](audio/track-lead.mp3)

## 5. Pads, on SWARM

Track 4, **PADS**, STRING SECTION, and 32 steps again. With SEQ RECORD on I hold a whole chord, turn the ENCODER until it says LASTS 8 STEPS, and let go. Four chords, half a bar each.

![STEPS while a chord is held, with the message LASTS 8 STEPS](img/track-chord-held.png)

I leaned on the pads as I held each one, and that's recorded too. It's not velocity: velocity is how hard I hit, once, and pressure is what I do after. **B3, then B1** shows it as a curve over the length of the step.

![The pressure recorded in step 1, flat at first and then rising across its eight steps](img/track-pads-pressure.png)

Pads and bass both want the bottom of the mix, and the bass needs it more. So on the pads' **EQ** page I turned LOW CUT up to about 270 Hz. On their own they sound a bit thin. With the bass, they sound clearer.

![The pads' EQ, with everything below about 270 Hz cut](img/track-pads-eq.png)

Then ECHO, with the HALL preset, which is all reverb and no repeats.

[Listen: all four tracks](audio/track-pads.mp3)

## 6. Mix, and the whole mix

**MUTE** opens MIX, and the ENCODER picks the track. The pads were far too loud, as pads always are when you've just made them, so they came down 5 dB. So did the drums. The bass went up 3, and the lead went up 5 and to the right.

![MIX, with a level meter for each of the four tracks](img/track-mix.png)

**B2** is the next page, MAIN, which is everything at once, and **B3** is its PRESETS. Turning plays each one over the song. I kept PUNCH: more low end, less at 300 Hz where things get muddy, and a bit of bite.

![MAIN PRESETS with PUNCH highlighted, described as DRUMS UP](img/track-main-presets.png)

A preset is only a place to start. **B2 again is the EQ**, five bands, and I wanted a little more air, so I turned 10 KHZ up. The name gets a star, PUNCH*, which means I've changed it. The first line of the list would save it as my own.

![EQ, page 3 of MIX: the curve of the PUNCH preset with the top lifted, and PUNCH with a star at the top right](img/track-main-eq.png)

The grey shape behind the curve is the song itself, live, from its lowest sounds on the left to its highest on the right. The EQ on each sound has the same picture, with only that sound in it, so I can see where something is before I turn a knob.

**B2 once more is OTT**, which pushes down what's loud and pulls up what's quiet, in the lows, mids and highs separately. A lot of it is a sound of its own. I used 25%, which brings the tails and the dust forward and leaves the drums hitting.

![OTT, page 4 of MIX, at 25 percent: the song's sound in grey, and a line showing how far each of the three bands is being turned down](img/track-main-ott.png)

[Listen: mixed](audio/track-mixed.mp3)

## 7. Scene 2: a breakdown

**SEQ again** from STEPS is SCENES. A scene is one section of the song: every track's notes, sound, effects, tape and mix. I'm always in one, and what I change belongs to it.

**Tap an empty pad** and it stores what I have as scene 2, and goes there. Now I can wreck it, because scene 1 keeps what it had.

![SCENES with scene 1 stored and scene 2 current](img/track-scene-2.png)

The drums are on tape, so that's what I take away: **SAMPLE RECORD, then ERASE + B2** on track 1. The tape in scene 1 is still there.

### A beat I didn't write

I loaded another kit, DUSTY BREAK, and let GEN have a go. **SHIFT + B3** from STEPS. It opens switched off, with a preview of what it would do, and **turning any knob starts it**.

![GEN on STRIKE, off, with the bottom line saying to turn any knob and it starts](img/track-gen-off.png)

On drums it writes a beat, and the knobs are about that: HOW BUSY adds or removes hits, and SHIFT + K1 is STYLE: HOUSE, BEAT, BREAK, TRAP or LATIN. I took BREAK and turned it up to 12. **B3, NEW,** gives another in the same style.

![GEN on, in the BREAK style, with a busy beat across eight drums](img/track-gen-beat.png)

[Listen: GEN's beat in the breakdown](audio/track-gen.mp3)

When I like one, **SHIFT + B3** prints it: it becomes plain steps, GEN goes off, and I can edit it like anything else.

![The printed beat as ordinary steps in STEPS](img/track-gen-printed.png)

### Grains on the pads

Same chords, but they shouldn't feel like the same section. On track 4, **KNOB FX**, the ENCODER to GRAINS, and **SHIFT + B3** for its presets. Every effect has them. They play as I turn, even if the effect was off.

![The presets for GRAINS, with SHIMMER DUST highlighted](img/track-grain-presets.png)

SHIMMER DUST cuts the pads into small pieces, plays them an octave up, and scatters them a little. The chords are still underneath, and the dust sits over them.

![GRAINS on, with the pieces of sound drawn as they're played](img/track-grains.png)

[Listen: the breakdown with grains](audio/track-grains.mp3)

## 8. Scene 3: play the arp, keep it

For the last section I wanted scene 1 back, but bigger. **Tap scene 1, then an empty pad**, and that's scene 3, a copy of it.

On track 3, **SAMPLE, then NOTE REPEAT** for the arp. I start the song, hold three notes, and it plays them one after another, up through two octaves. **LATCH** keeps it going when I let go.

![ARP on the lead, going up through two octaves of three held notes](img/track-arp.png)

An arp isn't written in the steps, so it would be gone when I stopped. **LOOP, LOOP presses it**, with the lead line that was playing under it, two bars onto the tape. It's part of the song now.

![The tape on track 3: two bars, one layer, with the arp and the lead in it](img/track-arp-pressed.png)

Tape goes in before the effects, so they still work on it. I put GRAINS on the tape with the REVERSE PIECES preset, and the arp starts answering itself backwards.

![GRAINS on the lead's tape, with the REVERSE PIECES settings](img/track-lead-grains.png)

[Listen: scene 3](audio/track-lift.mp3)

Synths start the arp on UP. Drums start on CHORD, everything held on every 1/16, because on drums that's a roll.

## 9. The song, and save

In SCENES, **B1 is SONG**. K1 is how many bars, and then I tap the scenes in order: 1, 2 and 3 for four bars each, then 2 again for two, to end on the dust. B1 again when I'm done, and PLAY starts from the top.

![Writing a song: scenes 1, 2, 3 and 2 again, and the BARS knob](img/track-song.png)

**SHIFT + ENCODER** is the menu. PROJECT, then push, saves it to the card.

![SCENES with SONG on and the message SAVED PROJECT-1](img/track-saved.png)

[Listen: the whole song again](audio/track-whole-song.mp3)

It took 234 presses, which includes every note.

## What I found on the way

Playing one song through found more than the thousands of small tests had, because each of those starts on the right page. All of these are fixed, or built:

**The sound of it**

- There was no EQ on the mix, and none on a sound unless I spent one of its two added effects on it. Both are here now.
- Effects started from one setting, and I had to know what the knobs did to get anywhere else. Every effect has presets now, 179 between them.
- CRUSH's DROPOUT muted nearly everything, even turned down low. It makes up to eight short gaps a second now.

**Finding a sound**

- There was no way to ask for "a bass". I had to know which engine makes one. Now B3 starts with KITS, BASSES, LEADS and PADS across every engine.
- The presets mostly showed off features. I added 40 everyday ones, and they come first.
- Some presets were 22 dB louder than others, so browsing them was a jump scare. They're all measured and levelled now.
- LATTICE began in a 19-note tuning, so it sounded out of tune next to everything else. It starts in the ordinary 12 now, and 19-EDO is a turn away.

**Playing in key**

- The only scale was minor. There are 22 now, Lydian included.
- ALL TRACKS set the synths I had, and forgot the ones I added after.

**Writing steps**

- The step cursor and the note length came along from the last track, so my first lead note landed in the middle of the bar.
- The drum grid was tiny, to leave room for a line that was usually empty. It uses the whole space until there's something to show.
- 32 steps drew four rows, two of them unused, and could show the wrong sixteen.
- The knobs still changed the sound while a list covered it. I couldn't see what I'd done.

**GEN and the arp**

- GEN opened switched off and silent, and didn't say so. That's why it seemed broken.
- On drums it was playing a melody across the kit. It writes beats now.
- The arp began on CHORD, so on a synth it stuttered the whole chord. And a quick tap could land between two beats and never play. Every tap plays now.

**Getting around**

- KNOB FX came back to the modulators if that's where I'd left it. It always opens on the chain.
- A third press of SEQ went to SOUND. It goes between STEPS and SCENES now, and SAMPLE is the way home.
- 16 LEVELS stayed on the screen after I'd gone to STEPS and back.
- Several messages covered the thing they were about, and a few labels were cut off.

## Next

- [Getting started](00-getting-started.md) goes slower, if this went fast.
- [Navigation](04-navigation.md) has every page in full.
- The [playable MAGPIE](https://thoughtgrain.github.io/magpie/play/) runs in a browser, so you can follow along without a unit.
