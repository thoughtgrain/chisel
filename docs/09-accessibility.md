# 09 · Accessibility

The monochrome screen helps here: with no color on screen, nothing can depend on color. The risks that remain are legibility on a small panel, hold-to-use gestures, and the pads' colors.

## Vision

- Values at least **18 px** bold monospace, labels at least **11 px**, on the 320 × 240 panel.
- **Ink 15.9:1, Dim 7.1:1** on the background. Every piece of text clears 7:1 (AAA). Faint (1.75:1) is decoration only, never text.
- The active parameter row is shown by **inverting** it, not by a color or a thin underline.
- **TEXT SIZE: LARGE** (MENU → TEXT AND TOUCH) swaps the picture for the three settings the knobs turn, at twice the size: values are 36 px. SHIFT shows the other three. Lists get bigger too. The step grid, the scenes and HELP keep their normal layout, because there the picture is the point.

![Large text on SOUND for LATTICE: MODEL, TIMBRE and COLOR fill the screen](img/large-text.png)

## Color independence

- The screen has no color.
- Tracks and modulators are identified by **shape** (△ □ ⬡ ○), the same way the S-4 does it. The shape shows on screen, and the track's pad color is a second cue, not the only one.
- Pad colors are Okabe-Ito blue, yellow, green and reddish purple, which stay distinct across the common forms of color blindness.
- Pad state uses **brightness tiers** (full / mid / ~15%), never hue.

## Motor

- Every hold has a way to do it without holding:

  | Hold | Instead |
  | --- | --- |
  | B2 while turning a knob, to map a modulator | SHIFT + B2 leaves mapping on until B2 is pressed |
  | SHIFT | Every SHIFT job is in the MENU by name |
  | A step while turning a knob, for a lock | SHIFT + SEQ, STEP EDIT: the picked step stays held, so nothing has to be |
  | Keys for the arp | LATCH, on the arp's first page |
  | A macro in PERFORM | B1 LATCH |
  | A Flex Beat pad | B3 HOLD |
  | Pressing hard (LEAN, TOUCH, 2ND) | BY: HOLD does the same from how long the pad is down |
  | HELP | A toggle, at the top of the MENU |
  | SHIFT + STOP, to leave | MENU → BACK TO AKAI'S OS |

- No double-taps. The S-4 latches TEMP with a double-tap; MAGPIE makes TEMP a toggle instead, because timing gestures exclude a lot of players.
- **PAD TOUCH** (same page) is LIGHT, NORMAL or FIRM. LIGHT gets a hard hit or a full lean out of much less force. FULL LEVEL (SHIFT + pad 1) plays everything at full strength, however softly it's hit.
- One-handed reach: still to check on a unit, that SHIFT and ERASE can be held while the other hand works the knobs and pads.

## Cognitive

- One way home: press the lit view button again to get back to SOUND.
- The screen always shows what B1–B3 do (along the top edge, right under them) and what the pads do (along the bottom edge).
- Every press answers. A button with nothing to do here says why, a setting the sound isn't using shows a dash, and nothing is lost by leaving.
- Labels mean what they say. That's the main point of the [label map](02-hardware.md): fewer things to unlearn.
- The MENU lists every SHIFT job by name, so none of them has to be remembered.
- **HELP** (first in the MENU) makes every control explain itself instead of acting, with a line drawing of the panel showing which controls have a job in the current view. It's a toggle, so it needs no timing or second hand.

## Hearing the screen

The MPC Sample has no screen reader, so MAGPIE says what's on its screen itself.

1. Connect the unit to a computer with a USB cable.
2. Open [Hear MAGPIE's screen](https://thoughtgrain.github.io/magpie/listen/) in Chrome, Edge or Firefox, press Connect, and allow MIDI.
3. Turn a knob. You'll hear its name and value.

Pressing Connect is what turns it on, and MAGPIE remembers it. That matters: a setting you can only find on the screen is no use to someone who can't see the screen. (It's also in MENU → TEXT AND TOUCH, as SCREEN READER.)

**What it says.** A new screen is described once: the track, where you are, what the knobs turn and what the three buttons do. After that it only says what you change. Turning a knob says the setting and its value once it stops. Moving through a list says the line you're on and how many there are. In HELP, every control says what it does.

**Whose voice.** The page writes the words into a live region, so your own screen reader reads them, at your own speed. If you don't use one, the browser can speak instead.

**How it travels.** The words go as MIDI SysEx, `F0 7D 43 48 01 text F7`, so any program that can receive MIDI could use them, and nothing goes over the internet. The code is in `src/ui/speak.cpp`.

The [playable MAGPIE](https://thoughtgrain.github.io/magpie/play/) does the same without a unit. I've tested it there and against a stand-in for the unit; it hasn't been tried on a real one, or by enough people who'd rely on it. If that's you, I'd like to know what it gets wrong.

## Photosensitivity

- Pads and screen never flash more than 3 times per second (WCAG 2.3.1), even at 200 BPM.
- APX's glitches are audio only; the screen never flickers in sync with them. They're never louder than the note was, dulled above 5 kHz and faded at every edge, because sudden harsh sounds can hurt, more so with hyperacusis.

## Testing checklist

- [ ] Every screen readable at arm's length in direct sunlight
- [ ] Every pad state distinguishable in a grayscale photo of the grid
- [ ] Every action possible one-handed using latches
- [ ] A whole song made with the screen covered, by ear alone
- [ ] No animation exceeds 3 flashes per second at 200 BPM
