# 19 · A techno track, start to finish

**It's on the card.** Open **BREAK TECHNO** in PROJECT (SHIFT + pad 16) and press PLAY, then take it apart. (Up to v0.7.2 it was called BREAK-IN.)

[The first song](16-a-whole-track.md) was slow and quiet. This one isn't. It's a rave record: a cut-up break running over a techno kick, a bass that leans on the wrong note, and big saw chords. I wanted to see if the new slicers hold up when a whole track depends on them, next to the parts of MAGPIE that were already there.

[Listen: the whole track, 2:06](audio/rave-whole-song.mp3)

> **How this was made.** The same way as the first one. Every press was played in the simulator, which runs the same code as the unit, and the audio is MAGPIE's own [export](04-navigation.md#exporting-without-the-sound) with nothing added. `make journey` plays it all again.

> **Finding the controls.** I name a button the way it's printed. **SAMPLE** and **SEQ** are the top row on the left side, and **KNOB FX** is just below SEQ. **SHIFT** and **PAD BANK** are side by side above the slider. **B1, B2 and B3** are above the screen, and **K1, K2 and K3** are the knobs under it. **The ENCODER** is the large dial to the right of the pads, with **−** and **+** below it. Under those is **SEQ RECORD**, and then **PLAY** in the corner. **LOOP** and **16 LEVELS** are the second row on the right side. Pad 1 is bottom left and pad 16 top right. The rest is in [Where everything is](12-the-panel.md).

## The plan

E Phrygian, 138 bpm. Phrygian is minor with a flat second, so the note right above the root is only a semitone away. E to F and back is most of what makes this sound like trouble.

- **Two drummers.** A kick on every beat is the floor. The break is a different drummer on top of it, and it's allowed to go wild, because the kick never does.
- **One break, four ways.** I play it once. After that SHUFFLE rearranges it, CRUMBS freezes it, and SLICER turns it back into steps.
- **The bass gets out of the way.** Kick and bass want the same space, so one ducks for the other.
- **Something happens every four or eight bars,** and it's as often something leaving as something arriving. Loud only works next to quiet.

| Part | Bars | What's playing | Scene |
|---|---|---|---|
| Intro | 4 | The break, nearly straight | 3 |
| Second drummer | 4 | The kick joins | 7 |
| Groove | 8 | And the bass | 2 |
| Drop | 8 | All of it, with the chords | 1 |
| Strip | 4 | Only kick and bass | 8 |
| Drop | 8 | All of it again | 1 |
| Breakdown | 8 | The break frozen, two long bass notes, a lot of air | 4 |
| Build | 4 | Rolls and a siren, then one beat of nearly nothing | 5 |
| Last drop | 8 | The break as steps | 6 |
| | 8 | And an acid line over the bass | 9 |
| Strip | 4 | Only kick and bass | 8 |
| Outro | 4 | The break again | 3 |

## 1. A break of my own

**Hold ERASE and press SEQ** for a clean start, and **hold TAP TEMPO and turn the ENCODER** to 138.

I could have loaded a break. Playing one is more fun, and nobody else has it. **B3, KITS,** ROCK KIT.

![The list of kits with ROCK KIT highlighted](img/rave-kits.png)

**SEQ**, **+ twice** for two bars, then **SEQ RECORD** with the sequencer stopped, and play what goes in each step. The loud snares are on 2 and 4. The quiet ones between them are *ghost notes*, hit at about a third of the strength. You don't notice them until they're gone, and they're what makes a break roll along instead of marching. In the second bar the last snare comes late, and a tom falls into the next time round.

![STEPS: two bars of kick, snare, hats and ghost notes](img/rave-break-steps.png)

[Listen: the break, as played](audio/rave-break.mp3)

Then **PLAY**, and **LOOP twice**. The two bars are on the track's tape.

![The break on the tape: two bars, one layer](img/rave-break-pressed.png)

## 2. Hand it to SHUFFLE

**SAMPLE, B3,** and SHUFFLE. There's a loop on the tape and I've picked something that cuts loops up, so it goes straight in.

![SHUFFLE, with the message that the loop on the tape is in it now](img/rave-tape-in-shuffle.png)

It starts out quite wild, so I went back to THE LOOP, IN TIME (**SHIFT + B3** for presets) and added things one at a time. SWAP to 35, REPEAT to 18, REVERSE to 8. Then on the next page KEEP to 1+3, so beats one and three are never touched. That one setting is the difference between a drummer showing off and a drummer falling over.

![SHUFFLE playing: most blocks climb in order, with some out of place, some split into rolls and one hollow](img/rave-shuffle.png)

**SEED** picks which shuffle. I turned it until I liked one. It'll play that one every time now, which means I can build a track on it.

**KNOB FX**, DRIVE, GLUE, which squeezes it together more than it dirties it. And on its **EQ**, LOW CUT at about 110 Hz, because the next track is about to have a better kick, and the hats down 4 dB.

[Listen: the same break in SHUFFLE](audio/rave-shuffle.mp3)

## 3. The kick

Track 2, 909 CLUB. Kick on every beat, clap on 2 and 4, open hat in the gaps. It's the plainest pattern there is, and it has to be. With the break jumping around, this is what everyone's feet are listening to.

It's four bars long, because **the last beat of the fourth has no kick**. For one beat the break is on its own, and then the floor comes back. It's the smallest possible event, and it stops the pattern from feeling like a loop.

![STEPS, the fourth bar: kicks on three beats, and nothing on the last](img/rave-four.png)

### A shorter kick

The kit's kick rings for 320 ms. At this tempo there are 435 ms from one kick to the next, so the low end never really stopped, and everything felt full all the time. DECAY down to about 130, and now there's a gap after every kick. The bass lives in that gap.

![The kick with DECAY at about 130](img/rave-kick-short.png)

Its **EQ** takes 4 dB out around 440 Hz, where kicks sound like boxes, and cuts everything under about 50. You can't hear what's down there, but the compressor can. The hats and the clap come down too, 9 dB and 5.

![The kick's EQ: rolled off at the very bottom, with a dip around 440 Hz](img/rave-kick-eq.png)

[Listen: break and kick](audio/rave-kick.mp3)

## 4. A bass that leans on F

Track 3, **BASSES**, REESE. That's three saws slightly out of tune with each other, so the note never sits still.

![The list of basses with REESE highlighted](img/rave-basses.png)

**16 LEVELS** turns the pads into a scale: K1 to E, K2 to PHRYG, and **SHIFT + B3** puts every track in the same key. **B1** for an octave down.

![16 LEVELS with ROOT at E, SCALE at PHRYG and the octave at minus 1](img/rave-phrygian.png)

Two bars, mostly E. It jumps up an octave on step 4, touches F on step 10, and ends on D, which wants to go back to E. I leaned on that last note as I held it. Nearly half the steps are empty.

![The bass in STEPS: short notes in groups, over two bars](img/rave-bass-steps.png)

### Make it duck

DRIVE with BASS GRIT gives it a few harmonics, so it's there on small speakers too. Then I turned past the end of the chain to **+ ADD** and picked GATE, with the PUMP preset. It closes the sound on every beat and lets it back up in between.

![GATE with the PUMP preset: closed at each beat, open between them](img/rave-pump-on.png)

That does two jobs. Kick and bass stop fighting, because they're never loud at the same moment. And the whole track starts to breathe in time, which is most of what people mean by pumping.

[Listen: with the bass](audio/rave-bass.mp3)

## 5. Chords

Track 4, **LEADS**, BIG SAW. Hold three pads and it's a chord. I play E minor three times, then slide the same shape up one pad to F. Same hand, one step over. Moving a whole chord without changing its shape is an old rave habit, and it comes from samplers: one recorded chord, played at different pitches.

![Writing the F chord in STEPS, held for three steps](img/rave-stab-held.png)

It goes round in four bars, and **the second bar is empty**. The chords ask, the bass answers. The third bar asks again and ends higher, on G. The fourth waits for most of its length and then steps from A minor back to F.

![The chords in STEPS: all four bars in the strip along the top, with two chords at the very end](img/rave-stab-steps.png)

Its **EQ** cuts below 370 Hz, because there's no room left down there, and above 6.5 kHz, because nine saws make plenty of fizz. ECHO with SLAP puts it in a small hard room.

[Listen: all four](audio/rave-stabs.mp3)

## 6. Loud, but not flat

**MUTE** for MIX. The kick comes down 3, and the bass and chords go up to meet it. Then **B2** for MAIN and **B3** for its presets: PUNCH.

![MIX with a level meter for each track](img/rave-mix.png)

Loud isn't the same as squashed. My first try had LEVEL and OTT up high, and the loudest moments were only 5 dB above the average. That's a wall, and a wall of drums sounds a lot like noise. So OTT is at 5%, COMP at 12% and WARMTH at 5%. The kicks stick out again, and it feels louder.

![OTT at 5 percent, over the live sound of the track](img/rave-ott.png)

[Listen: the drop](audio/rave-drop.mp3)

## 7. Take it apart

That's the fullest section, so it's scene 1. **SEQ, SEQ** for SCENES, and an empty pad stores a copy.

**Scene 2, the groove:** the chords muted.

**Scene 3, the intro:** kick and bass muted as well, and SHUFFLE on JUST A LITTLE. It's calmer, and it gives the break some of its bottom back, since it's alone. **Scene 7** is the same with the kick back in.

**Scene 8, the strip:** only kick and bass. It comes between the two drops, so the second one has somewhere to arrive from.

![SHUFFLE with JUST A LITTLE: almost a straight climb](img/rave-intro.png)

### The breakdown: stop time

Scene 4 is a copy of scene 1 with the kick muted. On track 1 I changed SHUFFLE for **CRUMBS**. The break stays, because a sample belongs to the track.

![CRUMBS presets with FROZEN highlighted](img/rave-frozen-presets.png)

FROZEN stands still inside one hit and plays it as a cloud of small pieces. I turned SPEED up a touch so it creeps forward, and wrote four notes, ten steps each. The other six are left to ring out in the echo. A hit that was over in a tenth of a second now lasts a second and a half, and you can hear what it's made of.

![CRUMBS holding a piece: dots are the grains it's playing right now](img/rave-frozen.png)

The bass drops to two long notes, E and then F, leaned on as they go.

![The bass in the breakdown: one long note in each bar](img/rave-bass-bare.png)

Track 4 is **MOSAIC** with ONE EVERY BEAT. It sorts a drum loop from dark to bright and plays pieces that sound alike. It says nothing at all for the first two bars, then pad 8 for a bar and pad 15 for the next, so it gets brighter just as the build arrives.

![MOSAIC with the pieces in order, and two of them lit](img/rave-mosaic.png)

[Listen: the breakdown](audio/rave-breakdown.mp3)

### The build

Four bars to get everyone back. Scene 5 is another copy of scene 1, with the bass muted. If the bass never leaves, there's nothing to drop.

- **SHUFFLE on DRILL.** Nearly every piece is a roll of two, three or four.
- **The kick doubles.** Every beat for two bars, then twice as often, then four times.
- **A snare roll** in the last bar. One held pad, twelve steps, leaning in as it goes.
- **SIREN** on track 4. One note for almost four bars, and I lean harder the whole way.

![The last bar of the build: kicks on every step, a held snare under them, and four empty steps](img/rave-kick-roll.png)

![SHUFFLE on DRILL: most of the blocks split into rolls](img/rave-drill.png)

And then **it stops**. The last four steps have no kick and no snare. SHUFFLE plays by itself, so I held each of those four steps and turned SKIP to 100, which locks it there and nowhere else. All that's left for one beat is the end of the siren.

![Step 64 held, with SKIP at 100 on the last four steps](img/rave-the-gap.png)

That beat does more for the drop than anything in the drop does.

[Listen: the build](audio/rave-build.mp3)

## 8. The last drop

It has to be the same drop and also more. Two changes, eight bars apart.

**The break as steps.** Track 1 becomes **SLICER**, and in the MENU, **SLICES TO STEPS** writes the loop into the sequencer, a piece for each hit. PITCH goes up 3, and that's the sped-up sound of a record on the wrong speed. The gaps that would leave are what FILL is for, and RING lets each hit die away.

![SLICER with the message: 13 pieces in 2 bars](img/rave-slices-to-steps.png)

![The break, written back as steps](img/rave-cut-steps.png)

**A second sound on the bass track,** for the last eight bars (scene 9). I'm out of tracks, so I press the bass to tape with **LOOP, LOOP**. It keeps playing, and the engine is free. RESO BASS goes on top. It's from PHASE BEND, and it has the squelch without any filter. LOW CUT at 180 Hz keeps it off the real bass.

![The bass on its tape: two bars](img/rave-bass-tape.png)

I didn't write its part. **SHIFT + B3** from STEPS is GEN, and turning any knob starts it. PULSES up to 11 out of 16 for a busy line with a few holes in it, and it stays in E Phrygian because the track does. Both sounds go through the same GATE, so the acid ducks with the bass.

![GEN on: eleven pulses out of sixteen](img/rave-gen-acid.png)

[Listen: the last drop](audio/rave-last-drop.mp3)

## 9. The song, and a file

In SCENES, **B1 is SONG**. K1 sets how many bars, and I tapped the scenes in the order of the table at the top.

![Writing the song: the parts along the bottom line](img/rave-song.png)

Save it from PROJECT. Then **MENU → EXPORT THE SONG**, and MIX AND FINISHED STEMS.

![EXPORT: the mix with finished stems, plain stems, or just the mix](img/rave-export.png)

That's the file at the top of this page.

It took 509 presses, which includes every note.

## What I found on the way

- **It was noisy, and it wasn't my mixing.** SIREN was mostly white noise. LATTICE's FM fed its own output back after COLOR had made it louder, so a bright sound fed back far more than it could stand. It feeds back before COLOR now, and MORPH stays a note all the way up.
- **DRIFT was noise too.** On all three synths it moved by a random step at every sample. That does wander, but the steps themselves are a hiss that sits on every note. It picks a place and eases over to it now. The bass in the first song had it as well.
- **The slices were too sharp.** SHUFFLE cut the loop at every step even when the next piece was simply the next bit of the same loop. It only cuts now when there's something to cut, and **SMOOTH** sets how one piece gives way to the next. On CRUMBS it lines each grain up with the one before, so they add up and don't cancel.
- **Backwards pieces were silent.** REVERSE started a slice on its very last sample, which is also where a slice going forwards stops, so it stopped.
- **There was no short way from the tape to a slicer.** I had a loop on the track and a tool for cutting loops, and no way to introduce them. Now picking a slicer takes the loop with it, and SHIFT + − puts it back on the tape.
- **Turning through the slicer presets told you nothing.** It played one hit, so every preset was the same kick. You hear a few pieces now, and SHUFFLE plays the loop.
