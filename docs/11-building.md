# 11 · Building it

Up to v0.4 this spec was a design on paper. As of late 2026, the MPC Sample community has mapped the box well enough that CHISEL can actually be built and run on a real unit, without flashing anything. This chapter is how I'd do it: what the hardware really is, how CHISEL runs on it, how it gets onto a unit, and what order to build it in.

Most of what follows comes from [MPC Sample Secrets](https://c1t1zen1.github.io/MPC-Sample-Secrets/hacks.html) ([repo](https://github.com/c1t1zen1/MPC-Sample-Secrets)), a community guide that links every claim to the person who proved it, and from the projects it points to. I've marked how solid each fact is. "Verified" means tested on hardware by someone, usually on one or two units. Nothing here is official unless I say so.

> **Read this first.** Everything in this chapter is unofficial. The safe path never writes to flash, and a reboot returns the unit to stock, but a root shell can still damage the device and can void the warranty. Back up projects first, never flash firmware from strangers, and never redistribute Akai's binaries.

## The hardware, for real

| Part | What it is | What it means for CHISEL | How solid |
| --- | --- | --- | --- |
| SoC | Rockchip RK3566: 4 × Cortex-A55, 2 GB RAM, no swap | Small cores only. DSP has to be lean, and the four tracks can spread across cores | verified |
| OS | Yocto "az0x" (scarthgap), Linux 6.12 PREEMPT_RT, systemd. Firmware 1.4 moved to 6.18 with LoadPin | A real-time kernel is already there. CHISEL is an ordinary Linux process and needs no kernel modules, so LoadPin doesn't matter | verified |
| Audio | AK4558 codec on I2S, **fixed 44.1 kHz**, 128-frame period (2.9 ms), opened as ALSA `hw:` directly | Every DSP cost is now a slice of a 2.9 ms deadline. No resampling, no other rates | verified |
| Screen | ST7796S, **320 × 240**, SPI, driven through DRM (also exposed as `/dev/fb0`). No GPU | The size this spec always assumed. CPU drawing only, and about 20 full frames per second over SPI | verified |
| Controls | A separate panel microcontroller speaking 3-byte MIDI over a 4 Mbit/s UART, visible to Linux as the ALSA rawmidi port "Control Surface" | CHISEL reads pads, buttons, knobs and fader and drives every LED with plain MIDI | verified |
| Storage | eMMC with a signed, dm-verity root filesystem. microSD is mounted **noexec** | CHISEL can't be installed into the system. It lives on the SD card and is copied to RAM to run | verified |
| USB-C | Gadget: UAC2 audio, MIDI and USB networking (the SSH link) | Development over SSH, and a USB MIDI link for the screen-reader companion idea | verified |

### The controls, in CHISEL's terms

The panel protocol is documented in [mpc-sample-lab](https://github.com/gospodindilly-ops/mpc-sample-lab) (`docs/control-surface-protocol.en.md`). The parts CHISEL depends on:

| Control | Message | Note for the design |
| --- | --- | --- |
| Pads | Note on, channel 10, velocity; **poly aftertouch** per pad, sent on change | APX on aftertouch works per pad, exactly as specced |
| Buttons | Note on/off, channel 1, 24 buttons | Everything CHISEL needs, including SHIFT tap vs hold, is decidable in software |
| K1–K3 | CC 16–18, absolute, 0–127 | Only 128 steps, so scaled takeover stays and **SHIFT + turn becomes fine adjustment**, as the printed "(fine)" suggests |
| FADER | CC 20, absolute, 0–127 | Same takeover rule as the knobs when the view changes its job |
| ENCODER | CC 100, relative ±1 | Endless, as the spec assumed |
| MAIN VOLUME | CC 19 | It's just a knob. The app does the volume, so CHISEL has to implement main level itself |
| Button LEDs | CC per LED: off, dim (~18%) or full. Some are two-colour | That's the three brightness tiers the spec already asks for |
| B1–B3 | **No LEDs** | Their on state can only live on screen, which is why the screen inverts the active B label |
| Pad LEDs | SysEx, one pad per message, 7-bit R, G, B | Full colour per pad. A full 16-pad repaint is 16 short messages, which costs nothing at 4 Mbit/s |

One detail to handle once: the panel sends the classic MPC drum-note layout for the pads, not 1–16 in order, so the input layer needs a remap table.

## How CHISEL runs

CHISEL is a **replacement app**, not a mod. The Rust [mpc-sample-sdk](https://github.com/ioma8/mpc-sample-sdk) is impressive, but it works by hooking the stock app from inside (`LD_PRELOAD`), so a mod lives inside Akai's UI and engine. CHISEL replaces both, so it follows the other model the community proved: stop the stock app, run your own binary that owns the audio device, the screen and the control surface, and bring the stock app back when you exit. [mpc-sample-lab](https://github.com/gospodindilly-ops/mpc-sample-lab) did exactly this with a from-scratch Sample Mode: 32 voices, about **3.3% of one core**, zero underruns, a ~100 KB static binary.

```
                 ┌──────────────── one process: /run/chisel ────────────────┐
 Control Surface │  input thread ──► event queue ──► UI thread (core 0)     │ ──► DRM /dev/dri/card0
 (rawmidi)  ────►│  pads, buttons,     lock-free      views, takeover,      │     320 × 240, ≤ 20 fps,
                 │  CCs, timestamps                   screen, LEDs          │     dirty rectangles only
                 │                                        │ param changes    │
                 │                                        ▼ (lock-free)      │
 ALSA hw: I2S ◄──│  audio thread (SCHED_FIFO) ─► track workers (cores 1–3)  │ ──► LEDs and pad colours
 44.1 kHz, 128   │  mixes, meters, deadline     lanes: source → … → effects │     back over rawmidi
                 └──────────────────────────────────────────────────────────┘
```

Why this shape:

- **The audio thread never waits on the UI.** Parameter changes go over a lock-free queue, nothing allocates in the audio path, and each 2.9 ms period renders the four lanes on worker cores. If a period runs late, the meter in the status bar is the first to know.
- **The screen is slow, so draw less.** At about 20 full frames per second, the renderer only sends the rectangles that changed: a value, a bar, a moving playhead. That also keeps the flash rule (no more than 3 flashes a second) easy to keep.
- **Core 0 is left for the UI and Linux.** The DSP budget in the spec becomes a real number: **100% means roughly 70% of three cores' time in each period**, leaving headroom for the scheduler. Every cost in [Devices](07-devices.md) is still an estimate until it's profiled, but now there's a clock to profile against.

### The source tree

CHISEL is written in **C++20** and cross-built with `zig c++` into one static AArch64 binary, so nothing needs installing on the unit. C++ suits a project with 11 devices and 23 effects that share a shape, it's the usual language for audio DSP, and it can call the community's C code directly. [M0](#build-order) exists now; later paths are marked as planned.

| Path | Job | Status |
| --- | --- | --- |
| `firmware/Makefile` | `make test` (host, sanitizers), `make sim` (PNG frames), `make device` (static AArch64) | M0 |
| `firmware/src/main.cpp` | The device loop: poll the panel, 20 fps frame clock, clean exit so the stock app always comes back | M0 |
| `firmware/src/hal/surface.*` | Control Surface rawmidi in and out: pad remap, buttons, CCs, button lights, pad colour SysEx | M0 |
| `firmware/src/hal/display.*` | The 320 × 240 canvas, `/dev/fb0` output, dirty rectangles | M0 (DRM later if fbdev is too slow) |
| `firmware/src/ui/` | The monochrome renderer: palette, 11 and 18 px fonts, the five screen zones | M0 |
| `firmware/src/core/` | M0's app today; then project state, views, takeover, the fader's jobs, HELP | M0, growing |
| `firmware/src/hal/audio.*` | ALSA `hw:` found through `/dev/snd/by-path/platform-sound` (the card number changes between boots), S32_LE, 2 channels, period 128 | planned, M1 |
| `firmware/src/dsp/` | Sources, the four core effects, inserts, APX, the lane runner and its cost meter | planned, M1–M5 |
| `firmware/gen/` | Generated code: the fonts now, and later C++ tables from `docs/data/chisel-map.json`, so the device keeps the single source of truth | M0, growing |
| `firmware/sim/`, `firmware/tests/` | Host simulator and tests; later a WebAssembly build for the walkthrough explorer | M0 |
| `tools/run-on-device.sh` | Copies the build to `/run` and runs it through the `systemd-run` swap below | M0 |
| `packaging/` | The SD-card autorun folder and a SampleBoot entry | planned |

How to build and run it is in [`firmware/README.md`](../firmware/README.md).

For drawing, [mpc-ui-toolkit](https://github.com/garrettjwilke/mpc-ui-toolkit) is CC0, so its DRM and drawing code can be vendored outright. CHISEL's own look (the palette, the inverted rows, the 11 and 18 px fonts) sits on top of it.

## How it gets onto a unit

From the community's risk ladder, CHISEL stays at **tier 4: a custom app running from RAM**. It never goes near tier 6 (persistent flash changes), which is blocked by firmware signing anyway.

| Stage | How | Why |
| --- | --- | --- |
| Developing | SSH over USB: on firmware 1.4, Akai's own **Developer Mode** (MIDI Config → Dev Enhancements); on 1.3, the community [root SSH](https://github.com/orrpunk-art/mpc-sample-root-ssh) package. Copy the binary to `/run`, then start it with `systemd-run`, which stops the stock app first and **always restarts it** on exit, crash or a time limit | A bad build costs a few seconds, never a brick |
| Players | A [SampleBoot](https://github.com/pxcm/SampleBoot) entry: copy CHISEL's release folder into `autorun/mods/` on the SD card and pick it from the boot menu | One card holds stock and CHISEL side by side. Stock is always a choice, and if CHISEL doesn't start within 60 seconds, stock starts instead |
| Never | Writing to the root filesystem or the factory partition | Signed and dm-verity protected. Any write breaks boot |

CHISEL doesn't patch Akai's app, so it shouldn't care much which firmware is installed. I'd still target both 1.3.0.12 and 1.4.0.8 and test both, because the SD autorun details and settings paths differ between them.

## How to develop without a unit in hand

1. **Host tests.** The core and DSP compile for a laptop. Every device gets a render test (silence in, known signal in, no NaNs, cost per period).
2. **The simulator.** The same core in a desktop window, and in WebAssembly inside the explorer on the walkthrough site, so the design site and the firmware can't drift apart.
3. **The emulator.** [virtual-mpc-sample](https://github.com/orrpunk-art/virtual-mpc-sample) runs the stock firmware in QEMU with a browser panel, SD card, USB networking and root SSH. It's the right place to test the real ALSA, DRM and rawmidi paths. It needs your own copy of the firmware update; it doesn't ship one.
4. **A real unit**, over SSH, through the `systemd-run` swap above.

## Build order

| Milestone | What works at the end of it |
| --- | --- |
| **M0 · Hello panel** ✓ | Read every control, light every LED, draw the status bar and B labels. Exit cleanly back to stock. **Built**, tested on the host and in the simulator; waiting for a run on a real unit |
| **M1 · One track** | SAMPLER on track 1 with Track view, a parameter page, −/+ rows, scaled takeover and WAVs from the SD card |
| **M2 · The lane** | GRAINS, RESONATOR, DRIVE, ECHO; reorder and bypass; the DSP meter reading real per-period time, replacing the estimates |
| **M3 · Views** | Scenes (128, with the fader morph), Mix, Perform, Mod |
| **M4 · Instruments** | STRIKE, LATTICE and APX, then Keys and Step |
| **M5 · The rest** | Insert library, WAVETABLE, SWARM, STRETCH, HELP, project save and load |

A side path worth doing early: firmware 1.4 lets the stock app load effects built with inMusic's official [Plugin Builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) (MIT) as Knob FX. GRAINS or RESONATOR built that way would let people hear CHISEL's sound before the full app exists, on a completely official path.

## What this changes in the spec

- **The screen is confirmed at 320 × 240.** Every size in [Screen](06-screen.md) stands. It's a colour panel, so the monochrome palette is a choice the firmware makes, and it costs nothing.
- **Frame rate.** Animations (meters, playheads, grain blocks) update small regions at most 20 times a second.
- **B1–B3 have no lights.** The inverted label on screen is the only on-state, which the design already does.
- **K1–K3 and the fader are 7-bit.** SHIFT + turn is fine adjustment.
- **MAIN VOLUME is software.** CHISEL owns main level.
- **GRAINS at 64 grains on four tracks is the main CPU risk.** For a sense of scale, the open-mpc porting brief measured a stompbox chain and a neural amp model at about 25% of one core each on this chip. I'd default GRAINS to 32 grains and make 64 a per-track option, then let profiling decide.

## Licensing

- CHISEL is **MIT** licensed, the same as most of the projects it learns from, so anyone can fork it or build on it.
- [mpc-ui-toolkit](https://github.com/garrettjwilke/mpc-ui-toolkit) is CC0, and [virtual-mpc-sample](https://github.com/orrpunk-art/virtual-mpc-sample), [SampleBoot](https://github.com/pxcm/SampleBoot), [mpc-sample-sdk](https://github.com/ioma8/mpc-sample-sdk) and inMusic's [Plugin Builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) are MIT.
- [mpc-sample-lab](https://github.com/gospodindilly-ops/mpc-sample-lab) has **no licence**. CHISEL uses the facts in its protocol notes (note and CC numbers) but copies none of its code.
- The screen fonts are baked from JetBrains Mono, under the SIL Open Font License 1.1, which allows embedding.
- CHISEL never ships Akai firmware, binaries or factory content.

## Still unknown

- Whether turning on Developer Mode is recorded permanently on the unit (SampleBoot's README says so; Akai hasn't confirmed).
- SampleBoot has an open black-screen issue on real 1.4 hardware.
- Most community findings were verified on one or two units.
- Three things M0 is built to check on first contact: which encoder value is clockwise, whether CC 57–64 light the PAD BANK A–H indicators, and whether the pad-colour SysEx counts pads from 0 in the same order as the pad notes.
- inMusic says "open to custom coding" versions of the MPC Sample are coming, with a Creator Lab at NAMM, Jan 28–30, 2027. That could make an official path that beats everything above, so this chapter should be re-checked after NAMM.

## Sources

- [MPC Sample Secrets: The Underground](https://c1t1zen1.github.io/MPC-Sample-Secrets/hacks.html) and its [repository](https://github.com/c1t1zen1/MPC-Sample-Secrets) (CC BY 4.0), synced 2026-11-29
- [mpc-sample-lab](https://github.com/gospodindilly-ops/mpc-sample-lab): control-surface protocol, audio and display notes, the RAM-only Sample Mode
- [open-mpc: MPC Sample porting brief](https://github.com/open-mpc/mpc-vst-plugins/blob/main/docs/MPC_SAMPLE.md): platform table and CPU measurements
- [mpc-ui-toolkit](https://github.com/garrettjwilke/mpc-ui-toolkit), [virtual-mpc-sample](https://github.com/orrpunk-art/virtual-mpc-sample), [SampleBoot](https://github.com/pxcm/SampleBoot), [mpc-sample-root-ssh](https://github.com/orrpunk-art/mpc-sample-root-ssh), [mpc-sample-sdk](https://github.com/ioma8/mpc-sample-sdk)
- inMusic (official): [Plugin Builder SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk), [az0x open-source components](https://github.com/inmusic-software/az0x-open-source)
