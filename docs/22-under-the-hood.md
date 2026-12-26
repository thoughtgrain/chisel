# 22 · Under the hood

The other pages say what MAGPIE does. This one is for when you want to know how, or why it's built that way. You don't need any of it to play.

## Telling a hand from an accident

Hands are bigger than buttons. The ENCODER sits right beside the pads, so a hard hit brushes it, and a finger resting on a button while you turn a knob used to take the knob's setting away. So MAGPIE asks a few questions before it believes something happened.

- **Is a knob turning?** Then no button or ENCODER click can change the page. The wait is 0.3 seconds after a quick turn and up to 1.5 after a slow one. SHIFT, ERASE, PLAY, STOP, TAP TEMPO and SEQ RECORD still work, because they belong with a turning knob.
- **Was it a whole press?** A button has to go down and come up, and stay down for at least 12 milliseconds. Nothing shorter is a finger. Buttons that go somewhere act when you let go.
- **Did a pad just get hit?** For a quarter of a second, the ENCODER, − and + are off. While you keep holding the pad, one click of the ENCODER is taken as a brush, and a second the same way counts. In STEPS they stay on, because holding a step and turning is the point.
- **Was the pad hit on purpose?** It needs a velocity of 10, or 50 while a knob is turning, because a turning hand shakes the pads. PAD TOUCH on LIGHT makes those 5 and 25.
- **Is one reading wild?** If a knob suddenly says it's far away, MAGPIE waits for a second reading that agrees.
- **Has a hold gone on too long?** KNOB FX, PAD BANK and B2 stop counting as held after four seconds without being used.

**A turn also stays with the setting it began on.** If a scene brings in another engine halfway through, the knob waits for you to stop.

When something is ignored, the screen says so: `IGNORED B1 · A KNOB WAS TURNING`.

All of this is tested. Every pad is pressed hard and every knob turned, on every engine and every screen, and the screen has to stay where it was. `make walk` plays long random sessions where each change of screen needs a reason. Some of them shake the panel on purpose, and [Building it](11-building.md#the-panel-sends-things-nobody-did) says why.

## Knobs that meet the setting

With SCALED takeover, a setting moves towards the knob in proportion to how far each has left to go. Turn the knob all the way and the setting gets there too, so they always meet.

```
when the knob moves from `last` to `pos`:
  room  = turning up ? 1 - last : last     # how far the knob can still go
  span  = turning up ? 1 - value : value   # how far the setting can still go
  value = value + (pos - last) * span / room
  if they're within 0.02 of each other: they've met
```

## Pressing to tape

MAGPIE always keeps the last 32 seconds of every engine, and notes which beat each moment fell on. That's why you can press late and still get a loop that's in time.

```
press(track):
  bars  = it has steps ? the shortest of 1, 2, 4, 8 the pattern fits exactly
                       : from the first note played to the last, rounded up to 1, 2, 4, 8
  loop  = the last `bars` of what the engine played, placed by the beat
  tape  = tape + loop        # the shorter one repeats
  steps, GEN and held notes come off the engine, and are kept for LIFT
```

## Finding the hits in a loop

[Tape to kit](04-navigation.md#tape-to-kit) works in four stages:

1. **Find each hit**, by listening for sudden jumps in the whole sound, then again in just the top of it. The second pass is how it hears a hat over a kick that's still ringing.
2. **Group the ones that are alike**, by how low, middle and high each one is and how long it rings, after taking away what was already sounding.
3. **Give each group to the drum it's most like.** Kicks land on BD, and the hats still cut each other off. It keeps the loudest hit with the most room to ring.
4. **Write the steps**, with how hard each hit was, and NUDGE for the ones off the grid.

Drums it found nothing for keep their synth.

## Printing GEN

GEN isn't random while it plays. Every choice comes from the step's number and a seed, so the same settings always give the same pattern, and NEW only changes the seed.

A print writes down the round that's playing, or the first one if you're stopped. Each step is worked out the way it would have played:

- GEN settings locked on a step are applied first, then MODE.
- Its notes become the step's note and chord, up to four, or drums with their accents. Velocity, length and timing come too.
- Repeats that fit inside a step become a ratchet. Longer ones are written on the steps they land on, if those are free.
- Steps MODE silenced are cleared.

A 128-step pattern catches eight rounds of a 16-step GEN, with its harmony moving. SHIFT and − undoes it.

## The order of the mix

The tracks are added together, then go through OTT, EQ and BASS, WIDTH, WARMTH, COMP, LEVEL, and last the limiter.

OTT is first for a reason. If the EQ came before it, OTT would hear your boost as too loud and turn it back down. So it's squash first, shape after. The Dirtywave M8 does it in that order too.

Up to 50%, OTT is added underneath the mix. Past that the mix itself fades out, and at 100% there's only OTT.

## Stems that add up

A compressor listens to the whole mix at once. If each track had its own copy, each copy would hear something different, and the four files wouldn't add up to the song. So the mix does its work once, MAGPIE writes down exactly how much it turned things up and down at every moment, and does the same to each track.

Stems are 32-bit float files. One loud track can go over what a 24-bit file can hold, even when the mix doesn't, and in a float file nothing is lost.

## Samples, memory and the card

**Samples are read into memory and played from there.** An SD card can stall for tens of milliseconds, and the audio needs a new block every 2.9. Most of what MAGPIE does also jumps around in a sample, which a card is slow at.

**Each sample is there once.** Projects, copies, undo and other tracks all share it. It's only copied when you start recording over it, so nothing else that uses it changes.

**They share 1 GB of the unit's 2.** The unit has nowhere to put the overflow, so running out would stop MAGPIE altogether. A sample that won't fit says what it needs and what's free.

**STREAM reads anything over a minute from the card**, a few seconds ahead of where it's playing. An hour costs a few hundred KB. The catch is that it only plays forwards. REVERSE and recording are off, and FREEZE holds the last quarter beat.

**Recording on STREAM goes straight to the card**, as `TAKE-T3-001.wav` and on, 24-bit stereo. A WAV stops at 4 GB, which is about four and a half hours. The audio only copies into a buffer and something else writes the file, so a slow card loses a moment of the take, never the sound you're hearing. If you quit in the middle, the file is still closed properly.

**LOOPER's tape** can be from 1 second to 6 minutes, which is 127 MB. It takes real memory only as it's written, and a FREE loop gives back what it didn't use.

## Following another clock

A tempo that's 0.1% out is a sixteenth late after a few minutes. So MAGPIE compares positions as well as tempo, and closes a small gap by running up to 2% fast or slow, which never skips a step. If the other machine jumps, MAGPIE jumps with it. STOP on MAGPIE always wins, until the other one starts again.

MTC goes out at 30 frames a second, and MAGPIE follows 24, 25, 29.97 drop-frame and 30. The hour is ignored, because many DAWs start their songs at 01:00:00:00.

Notes that come in over MIDI don't go back out through NOTES OUT, because a DAW would play them twice. MIDI THRU is for that, and it never sends anything back to the computer it came from.
