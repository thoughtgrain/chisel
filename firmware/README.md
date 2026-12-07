# CHISEL firmware

This is the code that runs CHISEL on an Akai MPC Sample. It's at **M0 · Hello panel**: it reads every control, drives every light, draws CHISEL's screen and gets out cleanly. There's no sound yet. The plan, and why it's built this way, is in [Building it](../docs/11-building.md).

> **Unofficial.** Running anything that isn't Akai's on an MPC Sample can void the warranty, and a root shell can damage the unit. CHISEL never writes to flash: it runs from RAM and the stock app comes back when it exits. Back up your projects first.

## Build

You need a C++20 compiler for the host build. The device build cross-compiles with zig (`pip install ziglang`), used only as a compiler.

```sh
cd firmware
make test     # host build with sanitizers; runs the tests
make sim      # renders a scripted session to build/sim/*.png and logs the MIDI sent back
make device   # build/device/chisel: one static AArch64 binary, no libraries needed on the unit
```

`make fonts` regenerates the bitmap fonts in `gen/` from JetBrains Mono (needs Pillow and `npm install` in `site/`). They're checked in, so you only need this if you change sizes or glyphs.

## Run it on a unit

1. Get SSH to the unit over USB-C: on firmware 1.4, Akai's **Developer Mode** (MIDI Config → Dev Enhancements); on 1.3, the community [root SSH](https://github.com/orrpunk-art/mpc-sample-root-ssh) package.
2. Run:

   ```sh
   MPC_SSH="ssh -p 2222 -i ~/.ssh/mpc_sample_client_ed25519 root@192.168.155.1" tools/run-on-device.sh 600
   ```

   It copies CHISEL to `/run`, and `systemd-run` stops the stock app, runs CHISEL for up to 600 seconds, then always starts the stock app again: on exit, on a crash and on the time limit.
3. Hold **SHIFT + STOP** for a second to leave sooner.

## What M0 does

| Control | What you'll see |
| --- | --- |
| Pads | Light in their column's track colour, brighter with velocity and pressure; the screen shows pad number, velocity and pressure |
| Buttons | Their light goes from dim to full while held. B1–B3 have no lights, so their label inverts on screen instead |
| K1–K3, FADER, MAIN VOLUME | Value and bar on the parameter rows |
| ENCODER | Running total, and the raw byte |
| SHIFT tapped alone | Toggles HELP (just a flag in M0), and SHIFT's light shows it |
| PAD BANK | Steps A–H and sends CC 57–64 |
| SHIFT + STOP, held 1 s | Clean exit: every light off, screen cleared |

M0 is also a probe for three things nobody has confirmed yet. If you run it, please report back:

- **Encoder direction.** Turn the ENCODER clockwise. Does the screen say `+1`? If not, flip `kEncoderClockwise` in `src/hal/surface.hpp`.
- **Bank lights.** Press PAD BANK. Does the matching A–H light come on?
- **Pad colour index.** Hit pad 1. Does pad 1 (bottom left) light, and in blue?

## Layout

| Path | Job |
| --- | --- |
| `src/hal/midi.*` | MIDI byte parser and builders |
| `src/hal/surface.*` | The panel: pad and button numbering, knob CCs, lights, pad colours, the rawmidi port |
| `src/hal/display.*` | The 320 × 240 canvas, `/dev/fb0` output, dirty rectangles, a PNG writer for the simulator |
| `src/ui/` | The palette, the baked fonts and the screen renderer (the five zones from the spec) |
| `src/core/app.*` | M0's behaviour |
| `src/main.cpp` | The device loop: poll the panel, 20 fps frame clock, clean exit |
| `sim/`, `tests/` | Host simulator and tests |
| `gen/` | Generated font headers (JetBrains Mono, SIL Open Font License 1.1) |

The panel's numbering comes from the community's reverse engineering, mainly [mpc-sample-lab](https://github.com/gospodindilly-ops/mpc-sample-lab)'s protocol notes and the [MPC Sample Secrets](https://c1t1zen1.github.io/MPC-Sample-Secrets/hacks.html) guide. No code was copied from those projects.

## Licence

MIT, like the rest of the repo. The bundled font data is JetBrains Mono under the SIL Open Font License 1.1.
