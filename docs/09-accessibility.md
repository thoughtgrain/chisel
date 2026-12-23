# 09 · Accessibility

The monochrome screen helps here: with no color on screen, nothing can depend on color. The risks that remain are legibility on a small panel, hold-to-use gestures, and the pads' colors.

## Vision

- Values at least **18 px** bold monospace, labels at least **11 px**, on the 320 × 240 panel.
- **Ink 15.9:1, Dim 7.1:1** on the background. Every piece of text clears 7:1 (AAA). Faint (1.75:1) is decoration only, never text.
- The active parameter row is shown by **inverting** it, not by a color or a thin underline.
- **Large mode** shows one parameter per screen in huge type. The ENCODER moves between the 8 parameters, and K1 adjusts.

## Color independence

- The screen has no color.
- Tracks and modulators are identified by **shape** (△ □ ⬡ ○), the same way the S-4 does it. The shape shows on screen, and the track's pad color is a second cue, not the only one.
- Pad colors are Okabe-Ito blue, yellow, green and reddish purple, which stay distinct across the common forms of color blindness.
- Pad state uses **brightness tiers** (full / mid / ~15%), never hue.

## Motor

- Every hold has a latch:

  | Hold | Latch |
  | --- | --- |
  | KNOB FX (mapping) | B1 MAP |
  | TEMP | it's a toggle, so there's nothing to hold (holding it only sets TEMP FADE) |
  | Step pad (parameter locks) | ENCODER PUSH opens LOCK on the selected step until pushed again |
  | Holding keys for the ARP | LATCH (ARP page, ENCODER on row 1) keeps the chord after you let go |
  | PAD FX macro (pressure) | B1 LATCH |
  | Scene chain and lock | B1 CHAIN and B2 LOCK stay on until pressed again |
  | Lane pad + −/+ (move an effect) | B2 MOVE stays on until pressed again |
  | Pressing hard (LEAN, TOUCH, 2ND) | BY: HOLD does the same from how long the pad is down |
  | HELP | a toggle in the MENU (SHIFT + ENCODER PUSH), again to leave |

- No double-taps. The S-4 latches TEMP with a double-tap; CHISEL makes TEMP a toggle instead, because timing gestures exclude a lot of players.
- Pressure curve and pad sensitivity are adjustable per user. APX's aftertouch depth has its own curve, so a light touch can still reach the glitch stage.
- One-handed reach: I need to check on a unit that SHIFT and ERASE can be held while the other hand works the knobs and pads.

## Cognitive

- One way home: press any view's button again to get back to SOUND.
- The screen always shows what B1–B3 do (along the top edge, right under them) and what the four action pads do (along the bottom edge, right above them).
- Every press answers. A button with nothing to do here says why, a setting the sound isn't using shows a dash, and nothing is lost by leaving.
- Labels mean what they say. That's the main point of the [label map](02-hardware.md): fewer things to unlearn.
- Holding SHIFT draws a legend of the current pad grid on screen.
- **HELP** (first in the MENU) makes every control explain itself instead of acting, with a line drawing of the panel showing which controls have a job in the current view. It's a toggle, so it needs no timing or second hand.

## Non-visual

- The device has no screen reader. CHISEL could stream its UI state over USB MIDI (SysEx) so a companion app reads it aloud. That depends on the SDK.
- Optional quiet ticks on the headphone bus confirm view and page changes.
- The walkthrough site announces every screen change through a polite live region, as a model for that stream.

## Photosensitivity

- Pads and screen never flash more than 3 times per second (WCAG 2.3.1), even at 200 BPM.
- APX's glitch stage is audio only; the screen never flickers in sync with it.

## Testing checklist

- [ ] Every screen readable at arm's length in direct sunlight
- [ ] Every pad state distinguishable in a grayscale photo of the grid
- [ ] Every action possible one-handed using latches
- [ ] Every screen state reported correctly over the SysEx stream
- [ ] No animation exceeds 3 flashes per second at 200 BPM
