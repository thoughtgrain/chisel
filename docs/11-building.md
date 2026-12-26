# 11 · Building it

The first part of this page is for putting MAGPIE on your MPC Sample. The rest is for anyone who wants to know how the unit works, or to work on MAGPIE.

> **Read this first.** This is unofficial, and it's at your own risk. MAGPIE runs from memory and doesn't write to the unit's own storage, and switching off and on brings Akai's software back. Still, back up your projects first. A program with this much access can damage a unit, and it can void the warranty. Never flash firmware from a stranger.

## How it gets onto a unit

You need an MPC Sample, a microSD card, and [the zip from the latest release](https://github.com/thoughtgrain/magpie/releases/latest). These steps are for Akai's firmware 1.4.

1. **Unzip it onto the card.** Copy `autorun.sh`, the `autorun` folder and the `MAGPIE` folder to the top of the card, not inside another folder. Put the card in the unit and switch on.
2. **Turn on Developer Mode.** This is Akai's own setting. Hold SHIFT (left side, just above the slider) and press pad 8 (second row from the bottom, right end) for MIDI Config. Scroll to the bottom, to Dev Enhancements (Beta). Press B3, the right button above the screen, for OK, and confirm.
3. **Switch off and on again.** Akai's software starts, and asks if you'd like to run the autorun script. Choose Yes. MAGPIE starts a few seconds later.

It asks each time you switch on, and No gives you Akai's software as usual. **To leave MAGPIE,** hold SHIFT and STOP for a second. STOP is to the left of PLAY, along the bottom right.

Your own samples go in `MAGPIE/samples` on the card.

**On firmware 1.3,** the same card works, and the unit asks in the same way. No Developer Mode is needed. **With [SampleBoot](https://github.com/pxcm/SampleBoot),** put the `autorun` folder in `autorun/mods/` and rename it `MAGPIE`, and it's in the boot menu.

### What it does to the unit

It starts a program and nothing more. Akai's software looks for `autorun.sh` on the card and runs it. MAGPIE's launcher copies MAGPIE into memory, waits for Akai's app to finish starting, stops it, and runs MAGPIE. When MAGPIE ends, or crashes, the launcher starts Akai's app again.

It never writes to the unit's own system. That part is signed, and a change to it would stop the unit from starting.

### From CHISEL

MAGPIE was called CHISEL until December 2026. To move a card over, copy the new `autorun.sh`, `autorun` folder and `MAGPIE` folder to the top of it, replacing the old `autorun`, and **leave the `CHISEL` folder where it is**.

The first start copies everything in `CHISEL` into `MAGPIE`: projects, samples, presets, synths, tunings, wavetables and settings. It says how far it's got, and it can take a while with a lot of samples. It copies, not moves, so nothing's lost if the power goes halfway, and it never replaces something that's already in `MAGPIE`. If the card's too full it says so and leaves everything alone.

Projects open as they were, and the ones that point at a sample in `CHISEL` find the copy. Once they do, the `CHISEL` folder can be deleted. `MAGPIE/from-chisel.txt` is there to say the copy's done.

With SampleBoot, the new one is a second entry in `autorun/mods/`, and the old CHISEL folder in there can go.

MAGPIE doesn't patch Akai's app, so it shouldn't care much which firmware is installed. One SD zip targets both 1.3.0.12 and 1.4.0.8; the autorun entry points differ, and the package carries both.

## For developers

Everything from here on is about the machine and how MAGPIE is built. Each fact says how solid it is. "Verified" means someone has tested it on hardware, usually on one or two units. The [sources](#sources) are at the end.

## The hardware, for real

| Part | What it is | What it means for MAGPIE | How solid |
| --- | --- | --- | --- |
| SoC | Rockchip RK3566: 4 × Cortex-A55, 2 GB RAM, no swap | Small cores only. DSP has to be lean. There's room to spread the four tracks across cores one day | verified |
| OS | Yocto "az0x" (scarthgap), Linux 6.12 PREEMPT_RT, systemd. Firmware 1.4 moved to 6.18 with LoadPin | A real-time kernel is already there. MAGPIE is an ordinary Linux process and needs no kernel modules, so LoadPin doesn't matter | verified |
| Audio | AK4558 codec on I2S, **fixed 44.1 kHz**, 128-frame period (2.9 ms), opened as ALSA `hw:` directly | Every DSP cost is now a slice of a 2.9 ms deadline. No resampling, no other rates | verified |
| Screen | ST7796S, **320 × 240**, SPI, driven through DRM. Firmware 1.3 also had `/dev/fb0`; 1.4 doesn't, so MAGPIE uses DRM dumb buffers with DIRTYFB. No GPU | The size this spec always assumed. CPU drawing only, and about 20 full frames per second over SPI | verified |
| Controls | A separate panel microcontroller speaking 3-byte MIDI over a 4 Mbit/s UART, visible to Linux as the ALSA rawmidi port "Control Surface" | MAGPIE reads pads, buttons, knobs and fader and drives every LED with plain MIDI | verified |
| Storage | eMMC with a signed, dm-verity root filesystem. microSD is mounted **noexec** | MAGPIE can't be installed into the system. It lives on the SD card and is copied to RAM to run | verified |
| USB-C | Gadget: UAC2 audio, MIDI and USB networking (the SSH link) | Development over SSH; MIDI notes, clock and controllers to and from a computer | verified |
| MIDI jacks | 3.5 mm TRS MIDI IN and OUT (type A), and a 5 V SYNC OUT | MAGPIE opens every ALSA rawmidi port that isn't the panel, and MIDI CONFIG's PORT picks the jacks, USB or both by the port's name. `MAGPIE_MIDI` lists device paths to skip the search | built, names unverified |

### The controls, in MAGPIE's terms

The panel protocol is documented in [mpc-sample-lab](https://github.com/gospodindilly-ops/mpc-sample-lab) (`docs/control-surface-protocol.en.md`). The parts MAGPIE depends on:

| Control | Message | Note for the design |
| --- | --- | --- |
| Pads | Note on, channel 10, velocity; **poly aftertouch** per pad, sent on change | APX on aftertouch works per pad, exactly as specced |
| Buttons | Note on/off, channel 1, 24 buttons | Everything MAGPIE needs, including SHIFT tap vs hold, is decidable in software |
| K1–K3 | CC 16–18, absolute, 0–127 | Only 128 steps and hard ends, so a knob is rarely where the value is: SCALED takeover by default |
| FADER | CC 20, absolute, 0–127 | Same takeover rule as the knobs when the view changes its job |
| ENCODER | CC 100, relative ±1 | Endless, as the spec assumed |
| MAIN VOLUME | CC 19 | It's just a knob. The app does the volume, so MAGPIE has to implement main level itself |
| Button LEDs | CC per LED: off, dim (~18%) or full. Some are two-colour | That's the three brightness tiers the spec already asks for |
| B1–B3 | **No LEDs** | Their on state can only live on screen, which is why the screen inverts the active B label |
| Pad LEDs | SysEx, one pad per message, 7-bit R, G, B | Full colour per pad. A full 16-pad repaint is 16 short messages, which costs nothing at 4 Mbit/s |

One detail to handle once: the panel sends the classic MPC drum-note layout for the pads, not 1–16 in order, so the input layer needs a remap table.

### The panel sends things nobody did

MAGPIE used to change screens by itself: a hard pad hit opened EFFECTS, a turn of K1 landed on another page. Two other firmwares for the MPC Sample had already met this, and reading their source is what pointed at the cause:

- [MPC 600 S](https://github.com/LA-2500/MPC-600-S) notes that turning a knob shakes the panel, which then reports buttons and light pads. A tester of theirs saw the KNOB FX screen open by itself.
- [EPICYCLE](https://github.com/tubedigga/EPICYCLE) guards against pages that turn from "knob/pad bleed", after knobs and after pads.

Both are MIT licensed. MAGPIE uses the findings, not the code, and the rules MAGPIE follows are in [chapter 4](04-navigation.md#the-rules).

**Why one made-up press did so much.** A stray KNOB FX press with no release looks exactly like KNOB FX being held, and a held KNOB FX used to turn the next pad into "open EFFECTS". So the screen moved on the pad that really was hit, not on the press nobody made, and that's why it looked random.

**How it's tested.** `make walk` has a session that shakes the panel: after a knob turns or a pad is hit, it adds presses that are never let go, releases that were never pressed, presses that last no time, and light pads, on every screen. The build before these rules moved 1,946 times for no reason in 360,000 events. This one didn't move once in 2.9 million.

**What isn't known yet.** That's a model built from what other people describe. I haven't captured these messages from my own unit. If `autorun/last-run.log` exists after a session, it lists every screen change with the panel messages just before it, and counts what was left out on the way out.

**Timing matters too.** The panel is read by a thread of its own that notes when each message came. Read after a slow frame, a quick press and its release arrive together, and look as if they'd lasted no time.

## How MAGPIE runs

MAGPIE is a **replacement app**, not a mod. The Rust [mpc-sample-sdk](https://github.com/ioma8/mpc-sample-sdk) is impressive, but it works by hooking the stock app from inside (`LD_PRELOAD`), so a mod lives inside Akai's UI and engine. MAGPIE replaces both, so it follows the other model the community proved: stop the stock app, run your own binary that owns the audio device, the screen and the control surface, and bring the stock app back when you exit. [mpc-sample-lab](https://github.com/gospodindilly-ops/mpc-sample-lab) did exactly this with a from-scratch Sample Mode: 32 voices, about **3.3% of one core**, zero underruns, a ~100 KB static binary.

```
                 ┌──────────────── one process: /run/magpie ────────────────┐
 Control Surface │  input thread ──► event queue ──► UI thread (core 0)     │ ──► DRM /dev/dri/card0
 (rawmidi)  ────►│  pads, buttons,     lock-free      views, takeover,      │     320 × 240, ≤ 20 fps,
                 │  CCs, timestamps                   screen, LEDs          │     dirty rectangles only
                 │                                        │ param changes    │
                 │                                        ▼ (lock-free)      │
 ALSA hw: I2S ◄──│  audio thread (SCHED_FIFO, off core 0)                   │ ──► LEDs and pad colours
 44.1 kHz, 128   │  mixes, meters, deadline     lanes: source → … → effects │     back over rawmidi
                 └──────────────────────────────────────────────────────────┘
```

Why this shape:

- **The audio thread never waits on the UI.** Parameter changes go over a lock-free queue, nothing allocates in the audio path, and each 2.9 ms period renders the four lanes one after another, on one core. If a period runs late, the meter in the status bar is the first to know.
- **The screen is slow, so draw less.** At about 20 full frames per second, the renderer only sends the rectangles that changed: a value, a bar, a moving playhead. That also keeps the flash rule (no more than 3 flashes a second) easy to keep.
- **Core 0 is left for the UI and Linux.** All the sound is made on one of the other three, so **100% DSP is one core with no time to spare**. This page used to say the tracks were shared across three cores. That was the plan, not what the code does. Sharing them would make room for about twice as much, but tracks feed each other (sidechains, sends, one track recording another), so they'd have to finish in the right order 345 times a second. It's worth doing once **MEASURE DSP** on a unit shows it's needed.

### Testing only what changed

`make check` looks at which files have changed and runs the tests for those screens, and nothing else. The map is one short list in `tests/changed.py`: `step_view.cpp` belongs to STEPS, `tape_view.cpp` to RECORD, and so on. `make check ONLY="steps screens:steps"` picks by hand, and `make check SINCE=main~3` compares with an older commit. GitHub does the same for every push. A test that I've changed runs too. Nothing ever decides to run all of them by itself: that's `make test` and `make walk`, or the button on GitHub, for the odd time it's worth it. A release doesn't test again. It checks that the build for that commit is green, and stops if it isn't.

The songs aren't made again either. A release has the projects as they're saved in `firmware/projects`, and the recordings and screens in these pages stay as they are until I run `make journey`. That only redoes a song whose script I've changed, or one I name: `make journey ONLY=blues`.

The slow part is a matrix of every knob and pad on every engine, so it's cut up by screen: `screens:steps`, `screens:effects`, `screens:sound` and so on.

### The source tree

MAGPIE is written in **C++20** and cross-built with `zig c++` into one static AArch64 binary, so nothing needs installing on the unit. C++ suits 11 devices and 23 effects that share a shape, it's the usual language for audio DSP, and it can call the community's C code directly. The whole design is built; the table is in [`firmware/README.md`](../firmware/README.md#how-its-built).

The parts that matter for the design:

- **`tools/gen_params.py`** turns every page in `docs/data/magpie-map.json` into typed parameters (unit, range, default), so the firmware boots into exactly the defaults this spec shows and can't drift from it.
- **`src/hal/`** talks to the panel (rawmidi), the screen (`/dev/fb0`) and the audio device (ALSA through kernel ioctls, no libasound).
- **`src/engine/`** is the lanes, budget, mixer, clock, scenes, modulators and macros. **`src/dsp/`** is every source and effect. **`src/ui/`** is every view.
- **`src/modules/`** reads the `.syn`, `.efx` and `.drm` files on the card, so a new synth, effect or drum needs none of the rest of this ([Your own synths, effects and drums](13-modules.md)).
- **`make sim`** runs a scripted session through every view and writes the screens as PNGs and the audio as a WAV, so the design can be checked without a unit.

For drawing, [mpc-ui-toolkit](https://github.com/garrettjwilke/mpc-ui-toolkit) is CC0, so its DRM and drawing code can be vendored outright. MAGPIE's own look (the palette, the inverted rows, the 11 and 18 px fonts) sits on top of it.

## How to develop on a unit

Work over SSH through the USB cable. On 1.4 that's Developer Mode, and on 1.3 it's the community [root SSH](https://github.com/orrpunk-art/mpc-sample-root-ssh) package. Copy the binary to `/run`, and start it with `systemd-run`, which stops Akai's app first and always starts it again, on exit, on a crash or after a time limit. A bad build costs a few seconds. The commands are in [`firmware/README.md`](../firmware/README.md). [EPICYCLE](https://github.com/tubedigga/EPICYCLE) showed that this way of starting works on 1.4.

## How to develop without a unit in hand

1. **Host tests.** The core and DSP compile for a laptop. Every device gets a render test (silence in, known signal in, no NaNs, cost per period).
2. **The simulator.** The same core in a desktop window, and in WebAssembly inside the explorer on the walkthrough site, so the design site and the firmware can't drift apart.
3. **The emulator.** [virtual-mpc-sample](https://github.com/orrpunk-art/virtual-mpc-sample) runs the stock firmware in QEMU with a browser panel, SD card, USB networking and root SSH. It's the right place to test the real ALSA, DRM and rawmidi paths. It needs your own copy of the firmware update; it doesn't ship one.
4. **A real unit**, over SSH, through the `systemd-run` swap above.

## Build order

All of these are built, and it runs on a real unit.

| Milestone | What works | Status |
| --- | --- | --- |
| **M0 · Hello panel** | Every control read, every light driven, the screen, a clean exit back to stock | built |
| **M1 · One track** | Sources with sound, Track view pages, −/+ rows, Catch takeover, WAVs from the card | built |
| **M2 · The lane** | GRAINS, RESONATOR, DRIVE, ECHO; reorder and bypass; the budget and a measured DSP meter | built |
| **M3 · Views** | 128 scenes with the fader morph, Mix with routing, Perform, Mod | built |
| **M4 · Instruments** | STRIKE, LATTICE, APX, Keys, Step | built |
| **M5 · The rest** | 23 inserts, WAVETABLE, SWARM, STRETCH, HELP, projects, main recording, TEMP, copy and paste, undo | built |
| **M6 · Stock parity** | The interaction redesign on the stock grammar, EMPTY tracks, external MIDI (notes, pressure, CCs, MIDI LEARN, program change, clock in and out, thru), MIDI CONFIG, INPUT CONFIG, METRONOME, COUNT-IN, CONTINUE, RECALL, FLEX BEAT, 16 LEVELS TYPE, CHOP NOTE ON, REC QUANTIZE, TIME CORRECT, WARP, takeover, the MENU and pad-free paths | built |
| **M7 · Hands and songs** | TOUCH (force, hold and pressure on STRIKE and the synths), TAPE, scenes that hold steps and tapes, SONG with bars and an end, scenes and song saved with the project, undo for takes, MTC and position-locked sync | built |
| **M8 · Sections** | Engines, effects, modulators and samples per scene, 2ND (a second sound that comes in on a hold or a lean), pressure in steps, takes as long as they're played, 8-bar patterns | built |
| **M9 · Kits and keeping** | Samples in STRIKE, tape to kit, sound to file, SLICER, SHUFFLE, MOSAIC and CRUMBS, stems, silent export, autosave and recovery, the POWER button | built |

What's simplified or still to come is listed in [`firmware/README.md`](../firmware/README.md#not-in-this-version).

A side path worth doing: firmware 1.4 lets the stock app load effects built with inMusic's official [Plugin Builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) (MIT) as Knob FX. GRAINS or RESONATOR built that way would let people hear MAGPIE's sound before the full app exists, on a completely official path.

## What this changes in the spec

- **The screen is confirmed at 320 × 240.** Every size in [Screen](06-screen.md) stands. It's a colour panel, so the monochrome palette is a choice the firmware makes, and it costs nothing.
- **Frame rate.** Animations (meters, playheads, grain blocks) update small regions at most 20 times a second.
- **B1–B3 have no lights.** The inverted label on screen is the only on-state, which the design already does.
- **K1–K3 and the fader are 7-bit.** 128 positions is all there is, so long ranges move in small jumps.
- **MAIN VOLUME is software.** MAGPIE owns main level.
- **GRAINS at 64 grains on four tracks is the main CPU risk.** For a sense of scale, the open-mpc porting brief measured a stompbox chain and a neural amp model at about 25% of one core each on this chip. A default of 32 grains, with 64 as a per-track option, is the likely answer once it's been measured.

## Licensing

- MAGPIE is **MIT** licensed, the same as most of the projects it learns from, so anyone can fork it or build on it.
- [mpc-ui-toolkit](https://github.com/garrettjwilke/mpc-ui-toolkit) is CC0, and [virtual-mpc-sample](https://github.com/orrpunk-art/virtual-mpc-sample), [SampleBoot](https://github.com/pxcm/SampleBoot), [mpc-sample-sdk](https://github.com/ioma8/mpc-sample-sdk) and inMusic's [Plugin Builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) are MIT.
- [mpc-sample-lab](https://github.com/gospodindilly-ops/mpc-sample-lab) has **no licence**. MAGPIE uses the facts in its protocol notes (note and CC numbers) but copies none of its code.
- The screen fonts are baked from JetBrains Mono, under the SIL Open Font License 1.1, which allows embedding.
- MAGPIE never ships Akai firmware, binaries or factory content.

## Still unknown

*Checked December 22, 2026: Akai's updater still offers 1.4.0.8, the version MAGPIE is built for, and Developer Mode's `autorun.sh` works as described here. The MPC Plugin Builder SDK builds effects that run inside the stock app, so it doesn't change how MAGPIE runs. It could carry MAGPIE's effects to people who stay on stock.*

- Whether turning on Developer Mode is recorded permanently on the unit (SampleBoot's README says so; Akai hasn't confirmed).
- SampleBoot has an open black-screen issue on real 1.4 hardware.
- Most community findings were verified on one or two units.
- Three things still to write down from a unit: which encoder value is clockwise, whether CC 57–64 light the PAD BANK A–H indicators, and whether the pad-colour SysEx counts pads from 0 in the same order as the pad notes.
- inMusic says "open to custom coding" versions of the MPC Sample are coming, with a Creator Lab at NAMM, Jan 28–30, 2027. That could make an official path that beats everything above, so this chapter should be re-checked after NAMM.

## Sources

- [MPC Sample Secrets: The Underground](https://c1t1zen1.github.io/MPC-Sample-Secrets/hacks.html) and its [repository](https://github.com/c1t1zen1/MPC-Sample-Secrets) (CC BY 4.0), synced 2026-11-29
- [mpc-sample-lab](https://github.com/gospodindilly-ops/mpc-sample-lab): control-surface protocol, audio and display notes, the RAM-only Sample Mode
- [open-mpc: MPC Sample porting brief](https://github.com/open-mpc/mpc-vst-plugins/blob/main/docs/MPC_SAMPLE.md): platform table and CPU measurements
- [mpc-ui-toolkit](https://github.com/garrettjwilke/mpc-ui-toolkit), [virtual-mpc-sample](https://github.com/orrpunk-art/virtual-mpc-sample), [SampleBoot](https://github.com/pxcm/SampleBoot), [mpc-sample-root-ssh](https://github.com/orrpunk-art/mpc-sample-root-ssh), [mpc-sample-sdk](https://github.com/ioma8/mpc-sample-sdk)
- inMusic (official): [Plugin Builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk), [az0x open-source components](https://github.com/inmusic-software/az0x-open-source)
