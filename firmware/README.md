# CHISEL firmware

This is CHISEL itself: the whole design from [the spec](../docs/README.md), as one C++ program that replaces the MPC Sample's stock app while it runs. It covers all four tracks with their lanes, the eight sources, the four core effects, the 23 inserts, APX, every view, scenes, modulators, macros, step patterns, HELP, sample loading, recording, and project save and load.

> **Status: complete, but never run on a real MPC Sample.** It builds for the device, passes 1,282 host checks under sanitizers, and runs end to end in the simulator, which renders every screen and writes the audio to a WAV. The first runs on hardware will surely turn up things only a unit can show. See [What's verified](#whats-verified-and-what-isnt).

> **Unofficial.** Running anything that isn't Akai's on an MPC Sample can void the warranty, and a root shell can damage the unit. CHISEL never writes to flash: it runs from RAM and the stock app comes back when it exits. Back up your projects first.

## Install it on a unit

CHISEL hasn't run on a real unit yet, so on firmware 1.4 I'd start with a timed run over SSH (below, under "Run it on a unit"): it always hands back to the stock app. Turn on **Developer Mode** first: MIDI Config → scroll to the bottom → Dev Enhancements (Beta) → B3 OK, then confirm Developer Mode itself. It starts an SSH server over USB-C; you log in as `root` with the password the screen shows.

For everyday use, [SampleBoot](https://github.com/pxcm/SampleBoot) is a boot menu that keeps the stock app one choice away. It's tested on 1.3.0.12; on 1.4 it has an open black-screen issue on real hardware.

1. Build the package (below), or download `chisel-sampleboot.zip` from a release.
2. Install SampleBoot on the SD card, then copy the `CHISEL` folder into `autorun/mods/`, so the card has `autorun/mods/CHISEL/autorun.sh`.
3. Switch on and pick CHISEL. If it doesn't start within a minute, SampleBoot starts the stock app instead.

Put your samples in `CHISEL/samples/` at the top of the card. Projects save to `CHISEL/projects/`.

## Build

You need a C++20 compiler for the host, and zig (`pip install ziglang`) as the cross-compiler.

```sh
cd firmware
make test      # host build with ASan/UBSan; runs the tests
make sim       # scripted session: build/sim/*.png screens, session.wav audio, midi-out.txt
make tour      # every device with sound through it (build/tour), and the sequencer (build/seq)
make device    # build/device/chisel: one static AArch64 binary, nothing to install on the unit
make package   # build/package/CHISEL (the SampleBoot folder) and chisel-sampleboot.zip
make params    # regenerate gen/devices.inc from docs/data/chisel-map.json
make fonts     # regenerate the screen fonts (needs Pillow and npm install in site/)
```

`gen/devices.inc` is generated from the spec's data map, so every device's labels, page order and defaults in the firmware are exactly the spec's. `tools/gen_params.py` gives each value a unit and range, and fails the build if it meets one it can't classify.

## Develop on a unit

With SSH to the unit (Developer Mode on 1.4, or the community [root SSH](https://github.com/orrpunk-art/mpc-sample-root-ssh) package on 1.3):

```sh
MPC_SSH="ssh -p 2222 -i ~/.ssh/mpc_sample_client_ed25519 root@192.168.155.1" tools/run-on-device.sh 600
```

It copies the build to `/run` and runs it through `systemd-run`, which stops the stock app first and always starts it again: on exit, on a crash, and after 600 seconds.

## How it's built

| Path | Job |
| --- | --- |
| `src/main.cpp` | Two threads: audio (SCHED_FIFO, off core 0, 128-frame periods) and UI (the panel and a 20 fps screen) |
| `src/hal/surface.*` | The control surface over rawmidi: pads with poly aftertouch, 24 buttons, K1–K3, MAIN VOLUME, FADER, ENCODER, button lights, pad colours |
| `src/hal/audio.*` | ALSA through kernel ioctls (no libasound): 44.1 kHz, S32_LE, stereo, in and out |
| `src/hal/display.*` | The 320 × 240 canvas, `/dev/fb0` output, dirty rectangles, PNG for the simulator |
| `src/core/params.*` | Units, ranges, formatting and the generated device table |
| `src/dsp/sources.*` | STREAM, LOOPER, SAMPLER, STRETCH, STRIKE, LATTICE, WAVETABLE, SWARM |
| `src/dsp/core_fx.cpp`, `inserts.cpp` | GRAINS, RESONATOR, DRIVE, ECHO, and the 23 inserts in seven families |
| `src/dsp/tuning.*` | The tuning tables, Scala .scl loading, and APX's four stages |
| `src/engine/engine.*` | Lanes and the DSP budget, mixer and routing, the sequencer (64-step patterns, conditions, ratchets, chords, parameter locks, live recording), scenes and morph, modulators including SEQ, macros, TEMP with fade, main recording |
| `src/engine/arp.*` | The arpeggiator: modes, octaves, chords, Euclidean rhythm with MUTATE, chance and LOOP |
| `src/engine/disk.*` | STREAM's long files from the card: a reader thread, a lock-free ring, seamless loops |
| `src/engine/files.*` | WAV in (any bit depth and rate) and out, projects as plain text |
| `src/ui/app.cpp`, `views.cpp` | Every view, knob takeover, HELP, lists, undo, lights |
| `src/ui/step_view.cpp` | Step view: pages, the grid and ROWS, step settings, parameter locks, the SEQ modulator's steps |
| `src/ui/arp_view.cpp` | The ARP page in Keys view |
| `src/ui/pictures.cpp` | A picture per insert and sample engine, drawn from its real parameters |
| `src/ui/screen.*`, `text.*` | The monochrome renderer and its device pictures |
| `packaging/` | The SD-card launcher and readme |

The UI thread changes the engine only while holding its lock, and the audio thread renders with a try-lock. A structural edit (adding an effect, loading a sample) can't be heard half-done: the worst case is one silent 2.9 ms period.

## What's verified, and what isn't

| Verified here | Needs a unit |
| --- | --- |
| Builds for AArch64 (static, ~1 MB) | That it starts, and the audio device opens as expected |
| 1,282 host checks: parsing, panel map, units, tunings, every device stable with random settings, lane rules and budget, scenes and morph, files, the app's views and gestures, a monochrome screen in every view | The three panel probes: encoder direction, PAD BANK lights on CC 57–64, the pad-colour index |
| A 20-second scripted session through every view, with audio | Real CPU cost on four Cortex-A55 cores (on this desktop the default project uses ~9% of one core) |
| | Whether the speaker and amp need ALSA mixer settings after the stock app stops |

## Not in this version

I built everything the views need. A few corners of the spec are simpler than it describes, or wait for the hardware:

- **MOD:** only the TRACK group. Each modulator has TYPE, RATE, AMOUNT, SHAPE and polarity (plus LENGTH and GLIDE for SEQ), rather than the spec's full eight-parameter pages.
- **RESONATOR** has 16 bands rather than 48, and **GRAINS** caps at 32 grains, until the CPU is measured.
- **STRETCH:** FORMANT and TRANSNT are kept in the pages but don't do anything yet.
- **Not yet:** metronome, MIDI in and out (and MIDI CONFIG), INPUT CONFIG, count-in, SAMPLE RECORD's recall, USB audio, the screen-reader SysEx stream, and using the other cores for DSP. Each shows a message on screen rather than doing nothing silently.

## Licence

MIT, like the rest of the repo. The screen fonts are baked from JetBrains Mono, under the SIL Open Font License 1.1. The panel's numbering comes from the community's reverse engineering, mainly [mpc-sample-lab](https://github.com/gospodindilly-ops/mpc-sample-lab) and [MPC Sample Secrets](https://c1t1zen1.github.io/MPC-Sample-Secrets/hacks.html). No code was copied from either.
