# 16 · A downtempo track, start to finish

**It's on the card.** Open **DOWNTEMPO** in PROJECT (SHIFT + pad 16) and press PLAY, then take it apart. (Up to v0.7.2 it was called WHOLE-TRACK.)

I wanted to know if MAGPIE works as an instrument, not as a list of features. So I started from an empty project and made a song. Every press is here, in order, and every screen is what I saw.

There's [a techno one](19-break-in.md) too, if you'd rather have it loud.

This is the second song I've made this way. The first had something happening on every step, and I could hear each feature but not much music. This one is slow and has room in it: the bass leads, the drums are played with held and leaned-on pads, and everything else stays out of their way.

[Listen: the whole song, 1:53](audio/track-whole-song.mp3)

> **How this was made.** I played it in the simulator, which runs the same code as the unit, with real press lengths and knobs that move a click at a time. The sound is the firmware's own output with nothing added. `make journey` plays it all again and remakes these pictures and recordings, so if I break the path from a sound to a song, I find out.

> **Finding the controls.** I name a button the way it's printed. **SAMPLE** and **SEQ** are the top row on the left side, and **KNOB FX** is just below SEQ. **SHIFT** and **PAD BANK** are side by side above the slider. **B1, B2 and B3** are above the screen, and **K1, K2 and K3** are the knobs under it. **The ENCODER** is the large dial to the right of the pads, with **−** and **+** below it. Under those is **SEQ RECORD**, and then **PLAY** in the corner. **LOOP** and **16 LEVELS** are the second row on the right side. Pad 1 is bottom left and pad 16 top right. The rest is in [Where everything is](12-the-panel.md).

## The plan

F sharp minor, 78 bpm, four bars to a phrase. I decided three things before I touched a pad, because they're what keep it open:

- **The bass carries the harmony.** It goes F♯, D, B, E. The keys play the same four notes the whole way through, and sound different each time because the bass has moved under them.
- **Every sound gets its own place.** Some of that is EQ, some is left and right, and most of it is *when*. If two things want the same beat, one of them moves or goes.
- **The song changes by adding and taking away.** I make the fullest section first, then copy it and remove things. That way I only have to get one mix right.

| Part | Bars | What's playing | Scene |
|---|---|---|---|
| Intro | 4 | Keys alone | 3 |
| Verse | 8 | Keys, bass, drums | 2 |
| Chorus | 8 | All of it, with strings | 1 |
| Break | 4 | Grains on the keys, and one bass note a bar | 4 |
| Peak | 8 | All of it, plus hand drums and an arp | 5 |
| Outro | 4 | Keys alone | 3 |

The way round MAGPIE is the same on every track: **SOUND** to pick and shape it, **STEPS** to write it, **EFFECTS** to place it. That's SAMPLE, SEQ and KNOB FX.

## 1. A clean project

**Hold ERASE and press SEQ** to clear the starting beat. Then **hold TAP TEMPO and turn the ENCODER** to 78.

![SOUND on track 1, STRIKE, with a message saying track 1's steps were cleared and SHIFT and minus undoes it](img/track-clean.png)

## 2. Drums, played with my hands

**B3, then KITS,** and ACOUSTIC KIT. Turning the ENCODER plays each kit, and pushing it keeps the one I'm on.

![The list of kits with ACOUSTIC KIT highlighted](img/track-kits.png)

What I want from the drums here isn't many hits, it's hits that do something. On STRIKE a tap and a hold are two different sounds, as they would be on a real drum. **B1** goes to the TOUCH page, which says what each drum does when I hold it:

- **Kick:** the foot stays on it, so it stops short.
- **Snare:** a press roll. Leaning makes it louder, letting off makes it fade.
- **Tom:** my hand leans on the skin, and the pitch bends up.

![TOUCH for the snare while I'm holding it](img/track-snare-touch.png)

### Write the hold, not only the hit

**SEQ**, then **+ twice** for 32 steps, then **SEQ RECORD** with the sequencer stopped. Now whatever I play goes into the current step when I let go. **Holding the pad and turning the ENCODER** sets how long it lasts, and how I lean while I'm holding is recorded with it.

The kick on step 12 is held for three steps. It's a short, stopped note between two open ones.

![The kick held in STEPS while recording, with the message LASTS 3 STEPS](img/track-kick-held.png)

Six steps into bar two there's a tom, three steps long, and I lean in as it rings. The pitch climbs, and that's the fill.

![The tom held in STEPS, with the message LASTS 3 STEPS](img/track-tom-leaned.png)

The last four steps are the snare, held and pushed: a roll that swells into the next bar. One pad, one step.

![The snare held in STEPS, with the message LASTS 4 STEPS](img/track-roll.png)

That's ten hits in two bars. The snare is on the third beat only, which makes 78 bpm feel like half of it, and leaves gaps long enough for the bass to talk in. The lines on the grid are the held ones.

![The first bar in STEPS: a few hits, and a line after the held kick showing how long it lasts](img/track-drums.png)

### An EQ for each drum

**SAMPLE**, then **B2** until it says EQ. It belongs to the drum I hit last. The kick gets 2 dB at the bottom and loses 4 around 440 Hz, where it sounded like a cardboard box.

![The kick's EQ: raised a little at the bottom, with a dip around 440 Hz](img/track-kick-eq.png)

I hit the hat and the same knobs are the hat's. LOW CUT up to 500 Hz, because a hat has no business down there, and the top up 4 dB. There are only three hats in the pattern, so they have to be heard.

![The hat's EQ: everything below 500 Hz cut, and the top raised](img/track-hat-eq.png)

[Listen: the drums](audio/track-drums.mp3)

## 3. The bass, which is the song

**PAD BANK + pad 2** for track 2. It's empty, so **SAMPLE** and any pad opens the list. **BASSES**, SYNTH BASS.

![The list of basses with SYNTH BASS highlighted, and the engine that makes each one on the right](img/track-basses.png)

**16 LEVELS** makes the pads a scale. K1 to F♯, K2 to MINOR. Then **SHIFT + B3**, ALL TRACKS, so every synth I add later is in the same key and I can't hit a wrong note. **B1** takes it down an octave.

![16 LEVELS with ROOT at F sharp, SCALE at MINOR and the octave at minus 1](img/track-bass-octave.png)

### Long note, short answer

**SEQ**, **+** until there are 64 steps (four bars), and **SEQ RECORD**. Each bar has the same shape: a long low note on the first beat, held for five steps, then nothing, then two short ones that lead to the next bar. The nothing is where the snare is.

![The bass in STEPS, with all four bars in the strip along the top: a long note at the start of each, and shorter ones after it](img/track-bass-written.png)

I placed the short ones by looking at the drum pattern. Kick and bass land together on the first beat, and after that they take turns: the bass answers the snare, then stops for the held kick in one bar and for the roll in the next. Neither has to be loud to be heard.

### Movement, slowly

**SHIFT + B2** is MAP. While it's on, turning a knob says how far a modulator should move it. I turned POS A, which is where in the wavetable the sound comes from, then **B3** to set the RATE to 2/1. It takes two bars to go round, so each long note has a slightly different colour, and I never hear it wobble.

![The modulator: a sine wave at a rate of 2/1, moving POS A by 50](img/track-bass-mod.png)

### How to make a bass stand out

Turning it up is the obvious way, and it mostly makes everything else sound small. What I hear as "the bass" on small speakers is its middle, not its bottom. So on its **EQ** I raised 800 Hz by 2 dB, and cut everything above 2 kHz, where a bass is only fizz.

![The bass's EQ, raised around 800 Hz](img/track-bass-eq.png)

Then **KNOB FX**, over to DRIVE, and **SHIFT + B3** for its presets. BASS GRIT adds harmonics above the note and keeps some of the clean bass underneath. It comes with DRIVE at 40, and I turned it down to 12. A little grit helps you hear the note. A lot is all you hear. There's no echo or reverb on it. The keys and strings will have both, and being dry next to them puts it right at the front.

![The presets for DRIVE, with BASS GRIT highlighted](img/track-drive-presets.png)

[Listen: drums and bass](audio/track-bass.mp3)

## 4. Keys that don't line up

Track 3, **KEYS**, ELECTRIC PIANO. It's already in F♯ minor.

![The list of keys with ELECTRIC PIANO highlighted](img/track-keys.png)

I wrote four notes going down: C♯, A, G♯, E. Then I made the pattern **20 steps long**. That's **B1** for NOTE, **B1** again for its second page, and **SHIFT + K1**.

![The keys' settings with STEPS at 20: four notes, then dots where the pattern has ended](img/track-keys-twenty.png)

Twenty steps is five beats, and everything else counts in fours. So the figure starts one beat later in every bar and only meets the first beat again after five bars. Four notes, and it doesn't sound like a loop.

### Sequence the sound, not only the notes

**B3** is VALUES. K1 goes through everything a step can hold, and I stopped at TIMBRE. The first and third notes are brighter and the other two darker, so it has a lean to it even though the notes are even.

![VALUES for TIMBRE: a bar on each of the four notes, two high and two low, and a solid block under each](img/track-keys-drawn.png)

### Get it off the bass

LOW CUT at 270 Hz on its **EQ**. The bass lives below that.

![The keys' EQ, with everything below about 270 Hz cut](img/track-keys-eq.png)

### An echo on one note

**KNOB FX**, ECHO, DOTTED PING. The repeats bounce left and right, between the beats. Then in STEPS, **hold step 14, and SHIFT with K2**: FEEDBACK goes to 75 for that note only. It's the last note before the rest, so its echoes fill the space, and the other three stay clean.

![Step 14 held, with FEEDBACK at 75 and a line below the grid that jumps up on that step](img/track-echo-one-step.png)

[Listen: with the keys](audio/track-keys.mp3)

## 5. Strings, leaned on

Track 4, **PADS**, SOFT STRINGS. One chord a bar. I hold it, turn the ENCODER to LASTS 12 STEPS, and lean in slowly before I let go. Twelve, not sixteen: the last beat of each bar has no strings, so every chord has to breathe in again.

![STEPS while a chord is held, with the message LASTS 12 STEPS](img/track-chord-held.png)

Leaning isn't velocity. Velocity is how hard I hit, once, and pressure is what I do after. **B1** three times, for NOTE's third page, shows what I did.

![The pressure recorded in step 49, rising across its ten steps](img/track-strings-pressure.png)

Their **EQ** is the other half of the bass's. LOW CUT at 350 Hz, and 5 dB *out* at 800, exactly where the bass went up. The strings on their own sound a little hollow. With the bass, I hear both.

![The strings' EQ: the lows cut, and a dip around 800 Hz](img/track-strings-eq.png)

Then ECHO with the HALL preset, which puts them at the back of the room.

[Listen: all four](audio/track-strings.mp3)

## 6. Mix

**MUTE** opens MIX, and PAD BANK + a pad picks the track.

- **Bass:** up 2 dB, in the middle. It's the loudest thing.
- **Drums:** down 3, in the middle.
- **Keys:** 30 to the left.
- **Strings:** down 4, and 20 to the right.

![MIX with a level meter for each track, the bass the highest](img/track-mix.png)

**B2** is MAIN, the whole mix at once, and **B3** its presets. Turning plays each one over the song. I kept WARM.

![MAIN PRESETS with WARM highlighted](img/track-main-presets.png)

Then I turned COMP and WARMTH *down*, to about 10%. Both make a mix feel bigger by closing the gaps between loud and quiet, and the gaps are what I like here. **B2** again is the EQ, with the song itself in grey behind the curve.

![EQ, page 3 of MIX: the WARM curve over the live sound of the song](img/track-main-eq.png)

**B2 once more is OTT**, for the same reason only at 8 to 10%. That's enough to lift the ends of the echoes.

![OTT, page 4 of MIX, at 10 percent](img/track-main-ott.png)

[Listen: mixed](audio/track-mixed.mp3)

## 7. Scenes: copy it, and take things away

What I have now is the chorus. **SEQ** from STEPS is SCENES, and **tapping an empty pad** stores a copy and goes there. What I change next belongs to the copy.

**Scene 2, the verse.** MUTE, track 4, **B3**. No strings. I also took the bass and drums down 2 dB, so the chorus arrives without being turned up.

![MIX with track 4 muted](img/track-verse.png)

**Scene 3, the intro and the ending.** Tracks 1 and 2 muted too. Keys alone.

![MIX with tracks 1, 2 and 4 muted](img/track-intro.png)

**Scene 4, the break.** I went back to scene 1 before storing this one, so it's a copy of the chorus and not of the intro. Drums and strings muted. Then on the bass I tapped away every short note, and only the four long ones are left.

![The bass's steps with one long note at the start of each bar](img/track-bass-less.png)

It has the same keys, but they shouldn't feel like the same section. **KNOB FX**, GRAINS, **SHIFT + B3**, SHIMMER DUST. It cuts the piano into small pieces and plays them an octave up.

![The presets for GRAINS, with SHIMMER DUST highlighted](img/track-grain-presets.png)

![GRAINS on, with the pieces of sound drawn as they're played](img/track-grains.png)

[Listen: the break](audio/track-break.mp3)

## 8. The peak: two sounds on one track

Scene 5 is another copy of scene 1. I'm out of tracks, and I want more drums and an arp. This is what tape is for.

### Press the drums, play over them

**PLAY** on track 1, let it go round, and press **LOOP twice**. The two bars I heard are on tape, with the rolls and the bent tom in them. They keep playing, and the engine is free. I didn't have to arm anything, because MAGPIE always keeps the last 32 seconds. **B2 LIFT** takes it off again and gives the steps back.

![The tape on track 1: two bars, one layer, with the drums drawn along it](img/track-pressed.png)

Now the same track can be HAND DRUMS as well. Before I wrote anything with them I turned their low drum down to -15, and the whole kit down 5. There's already a kick, and a second one would sit right on the bass.

![SOUND for the low hand drum with LEVEL at about minus 15](img/track-hand-kick-down.png)

### A beat I didn't write

**SHIFT + B3** from STEPS is GEN. It opens switched off with a preview, and turning any knob starts it.

![GEN on STRIKE, off, with the bottom line saying to turn any knob and it starts](img/track-gen-off.png)

SHIFT + K1 is STYLE, and I took LATIN. Then HOW BUSY all the way down to 2. That's a few taps around the drums I already have, not a second set of them. **SHIFT + B3** prints it as ordinary steps.

![GEN on, in the LATIN style with HOW BUSY at 2: a few hits across the drums](img/track-gen-beat.png)

[Listen: GEN's hand drums over the tape](audio/track-gen.mp3)

### An arp, kept

On track 3, **SAMPLE, then NOTE REPEAT**. **B1 twice** makes it slower, down to 1/8, over two octaves with LATCH on. I start the song, hold G♯, C♯ and E, and let go.

![ARP on the keys at 1/8, going up through two octaves](img/track-arp.png)

An arp isn't in the steps, so it would be gone when I stopped. **LOOP, LOOP** presses it onto the tape together with the piano under it, eight bars of both.

![The tape on track 3: eight bars, one layer](img/track-arp-pressed.png)

Tape goes in before the effects, so they still work on it. GRAINS with REVERSE PIECES makes the arp answer itself backwards.

![GRAINS on the keys' tape, with the REVERSE PIECES settings](img/track-keys-grains.png)

[Listen: the peak](audio/track-peak.mp3)

The peak has twice as many parts as the verse, and it's only about 1 dB louder. It sounds bigger because of what's in it.

## 9. The song, and save

In SCENES, **B1 is SONG**. K1 is how many bars, and I tap the scenes in order: 3 for four bars, 2 and 1 for eight each, 4 for four, 5 for eight, and 3 again for four. B1 when I'm done, and PLAY starts from the top.

![Writing a song: six parts along the bottom line, and the BARS knob](img/track-song.png)

**SHIFT + ENCODER** is the menu. PROJECT, then push, saves it to the card.

![SCENES with SONG on and the message SAVED PROJECT-1](img/track-saved.png)

[Listen: the whole song again](audio/track-whole-song.mp3)

It took 314 presses, which includes every note.

## What I found on the way

Playing songs through found more than the thousands of small tests had, because each of those starts on the right page. All of these are fixed, or built.

**This time round**

- A held drum looked the same as a tap on the steps grid. It has a line now, as long as it lasts.
- The snare in ACOUSTIC KIT wasn't one. The MODAL snare had a drum and no wires under it, so it sounded like a tom, and SNAP did next to nothing. It has wires now, and SNAP is how much of them I hear.
- The arp's SLOWER made it faster, and FASTER made it slower.
- STEPS opened on the drum's EQ if I came from TOUCH. It opens on the drum's sound.
- The LASTS message covered the grid I was writing on. It sits lower now.
- A song with more than five parts lost the end of its line. It fits six, and counts the rest.

**And from the first song:**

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
