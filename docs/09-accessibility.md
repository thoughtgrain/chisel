# 09 · Accessibility

I want anyone to be able to make a whole song on this. That means without seeing the screen, without telling colors apart, without pressing hard, and with one hand. This page says what's there for each of those, and what I haven't checked yet.

Nothing here is a special mode for some people. Large text helps on a dark stage. Speech helps when you're looking at something else. Use whatever suits you.

**A lot of this is in the MENU, under TEXT AND TOUCH.** To get there, hold SHIFT (left side, just above the slider) and push the ENCODER, the large dial to the right of the pads.

## Finding your way by touch

[Where everything is](12-the-panel.md) describes the whole panel in words, by position. The other pages say where a control is too, and never only by its color or its label.

**HELP** teaches you the panel itself. It's the first line of the MENU. While it's on, touching a control says what it does and doesn't change your sound. With the [spoken screen](#hearing-the-screen) on, you'll hear it.

## Vision

- **Large text.** TEXT SIZE: LARGE shows three settings at a time instead of six, at twice the size. Lists get bigger too. SHIFT shows the other three. The step grid, the scenes and HELP stay as they are, because there the picture is the point.
- **Strong contrast.** All text is at least 7:1 against its background, the strictest level in WCAG. Most of it is nearly 16:1.
- **What's active is shown by swapping light and dark**, never by a color or a thin line.

![Large text on SOUND for LATTICE: MODEL, TIMBRE and COLOR fill the screen](img/large-text.png)

## Color independence

- **The screen is black and white**, so nothing on it can depend on color. Red shows only while you're recording, and the word REC is always beside it.
- **Every track has a shape as well as a color:** triangle △, square □, hexagon ⬡ and circle ○.
- **Pads show what they're doing by brightness**, not color. The four track colors are ones that stay distinct for most kinds of color blindness.

## Motor

**You never have to hold two things.** Everything you'd hold has another way:

| Instead of holding | Do this |
| --- | --- |
| SHIFT and another control | Find it by name in the MENU |
| A step while you turn a knob | STEP EDIT, which is SHIFT and SEQ or in the MENU, holds it for you |
| B2 while you turn a knob, to tie a modulator | SHIFT and B2 keeps it on until you press B2 |
| Notes for the arp | LATCH, on the arp's first page |
| An effect pad in PERFORM | B1, LATCH |
| A Flex Beat pad | Turn the ENCODER to it, and push |
| SHIFT and STOP, to leave | BACK TO AKAI'S OS, in the MENU |

**You never have to press hard.** On TOUCH, 2ND and LEAN, holding a pad does what leaning does: set BY to HOLD, or use the HOLD setting. **PAD TOUCH** on LIGHT gets a full hit out of a gentle one, and **FULL LEVEL** (SHIFT and pad 1) makes every hit full strength.

**You never have to use the pads to get around.** The ENCODER, its push and the three buttons above the screen go everywhere.

**There are no double-taps**, and nothing you have to do quickly to get right.

**Accidents are ignored.** A brushed button or a shaken pad [shouldn't do anything](22-under-the-hood.md#telling-a-hand-from-an-accident), and SHIFT and − undoes what does get through.

Not checked yet: whether one hand can hold SHIFT or ERASE and reach everything else. I need a unit and more hands than mine for that.

## Cognitive

- **SAMPLE, the top left button, is always the way home.**
- **The screen says what the buttons and pads do**, on every screen, in the same place.
- **Every press answers.** If a button has nothing to do here, it says why.
- **The labels mean what they say**, so there's less to learn.
- **There's nothing to memorize.** The MENU has every shortcut by name.
- **You can't lose your work by leaving.** MAGPIE keeps it.

## Hearing the screen

The MPC Sample has no screen reader, so MAGPIE says what's on its screen itself.

1. Connect the unit to a computer with a USB cable.
2. Open [Hear MAGPIE's screen](https://thoughtgrain.github.io/magpie/listen/) in Chrome, Edge or Firefox, press Connect, and allow MIDI.
3. Turn a knob. You'll hear its name and value.

Pressing Connect is what turns it on, and MAGPIE remembers it. A setting you can only find on the screen is no use to someone who can't see the screen. (It's also in TEXT AND TOUCH, as SCREEN READER.)

**What it says.** A new screen is described once: the track, where you are, what the knobs turn and what the three buttons do. After that it only says what you change. Turning a knob says the setting and its value once it stops. Moving through a list says the line you're on and how many there are. In HELP, every control says what it does.

**Whose voice.** The page writes the words into a live region, so your own screen reader reads them, at your own speed. If you don't use one, the browser can speak instead.

**How it travels.** The words go as MIDI SysEx, `F0 7D 43 48 01 text F7`, so any program that can receive MIDI could use them, and nothing goes over the internet. The code is in `src/ui/speak.cpp`.

The [playable MAGPIE](https://thoughtgrain.github.io/magpie/play/) does the same without a unit. This is still in progress. I've tried it myself, and I'm working on making it better. If you'd rely on it, I'd like to know what would help.

## Flashing, and sudden sounds

- Pads and screen never flash more than 3 times per second (WCAG 2.3.1), even at 200 BPM.
- APX's glitches are only in the sound. The screen never flickers with them.
- Those glitches are [kept gentle](08-instruments.md#apx) too: never louder than the note, softened at the top and faded at the edges. Sudden harsh sounds can hurt, more so with hyperacusis.

## Still to test

This is what I'd like to have checked properly, with people other than me:

- [ ] Every screen readable at arm's length in direct sunlight
- [ ] Every pad state distinguishable in a grayscale photo of the grid
- [ ] Every action possible one-handed using latches
- [ ] A whole song made with the screen covered, by ear alone
- [ ] No animation exceeds 3 flashes per second at 200 BPM
