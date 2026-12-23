# CHISEL firmware

This is CHISEL itself: the whole design from [the spec](../docs/README.md), as one C++ program that replaces the MPC Sample's stock app while it runs. It covers all four tracks with their lanes, the eight sources, the four core effects, the 23 inserts, APX, every view, scenes, modulators, macros, step patterns, HELP, sample loading, recording, and project save and load.

> **Status: complete, but never run on a real MPC Sample.** It builds for the device, passes more than 24,000 host checks under sanitizers, and runs end to end in the simulator, which renders every screen and writes the audio to a WAV. The first runs on hardware will surely turn up things only a unit can show. See [What's verified](#whats-verified-and-what-isnt).

> **Unofficial.** Running anything that isn't Akai's on an MPC Sample can void the warranty, and a root shell can damage the unit. CHISEL never writes to flash: it runs from RAM and the stock app comes back when it exits. Back up your projects first.

## Let GitHub build it

I don't want you to need a compiler just to try this, so [a workflow](../.github/workflows/build.yml) builds it on every push to `main` that touches the firmware. Open the repo's **Actions** tab, pick the latest **Build** run, and download `chisel-0.5-sd.zip` from **Artifacts** at the bottom. You need to be signed in to GitHub, and GitHub deletes artifacts after a while (90 days unless the repo says otherwise). To build again without changing anything, press **Run workflow**.

The tests run beside the build, not before it, because they take much longer. That means a zip can be there while the tests are still going: wait for the green tick before you put it on a card.

## Install it on a unit

`make package` builds `chisel-0.5-sd.zip`, laid out as the top of the SD card. One zip covers firmware 1.4, 1.3.0.12 and SampleBoot; `CHISEL-README.txt` inside it has the steps for each.

On **firmware 1.4** it uses Akai's own Developer Mode and nothing else:

1. Turn on Developer Mode: SHIFT + pad 8 (MIDI CONFIG) → scroll to the bottom → Dev Enhancements (Beta) → B3 OK, then confirm Developer Mode.
2. Copy `autorun.sh`, `autorun/` and `CHISEL/` to the top of the card.
3. Switch on. The stock app starts and asks to run the autorun script; choose Yes, and CHISEL starts a few seconds later.

How that works: on 1.4 the stock app looks for `autorun.sh` at the root of the card, asks once per boot, and runs it through systemd while it carries on starting. CHISEL's `autorun.sh` hands over to `autorun/autorun.sh`, which copies CHISEL to RAM and queues it as its own systemd unit. That unit waits for the stock app to finish starting, stops it, runs CHISEL, and starts the stock app again when CHISEL exits or crashes. I learned the 1.4 entry point from [EPICYCLE](https://github.com/tubedigga/EPICYCLE), which runs this way on 1.4; the launcher is CHISEL's own.

On **1.3.0.12** the unit runs `autorun/autorun.sh` itself when `autorun/autorun.check` matches; the packager writes it. With [SampleBoot](https://github.com/pxcm/SampleBoot), the `autorun` folder goes into `autorun/mods/` renamed `CHISEL`.

Put your samples in `CHISEL/samples/` at the top of the card. Projects save to `CHISEL/projects/`, presets to `CHISEL/presets/`. Synths and effects of your own go in `CHISEL/modules/` as `.syn` and `.efx` text files ([how to write one](../docs/13-modules.md)); a few examples are there already. Scala tunings go in `CHISEL/tunings/` and wavetables in `CHISEL/wavetables/`; both are in the MENU.

To leave, hold SHIFT + STOP for a second, or pick BACK TO AKAI'S OS in the MENU. What you were doing is kept as LAST-SESSION. If CHISEL ever stops answering for a minute it leaves by itself, and the launcher starts the stock app again.

## Hear the screen

CHISEL says what's on its screen over USB MIDI. Open [this page](https://thoughtgrain.github.io/chisel/listen/) in Chrome, Edge or Firefox, connect the unit, and press Connect. The page is `web/listen/`, and [Accessibility](../docs/09-accessibility.md#hearing-the-screen) has the details.

## Build

You need a C++20 compiler for the host, and zig (`pip install ziglang`) as the cross-compiler.

```sh
cd firmware
make test      # host build with ASan/UBSan; runs the tests
make sim       # scripted session: build/sim/*.png screens, session.wav audio, midi-out.txt
make tour      # every device with sound through it (build/tour), and the sequencer (build/seq)
make device    # build/device/chisel: one static AArch64 binary, nothing to install on the unit
make package   # build/package/chisel-0.5-sd.zip: the top of the SD card, for 1.4, 1.3 and SampleBoot
make web       # build/web: the same firmware in a browser, with the .syn/.efx editor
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
| `src/modules/*` | Synths and effects from text files: a compiler to a short list of operations, and the machine that plays them a period at a time. Also the preset reader |
| `src/core/params.*` | Units, ranges, formatting and the generated device table |
| `src/dsp/sources.*` | STREAM, LOOPER, SAMPLER, STRETCH, STRIKE, LATTICE, WAVETABLE, SWARM |
| `src/dsp/core_fx.cpp`, `inserts.cpp` | GRAINS, RESONATOR, DRIVE, ECHO, and the 23 inserts in seven families |
| `src/dsp/tuning.*` | The tuning tables, Scala .scl loading, and APX's four stages |
| `src/engine/engine.*` | Lanes and the DSP budget, mixer and routing, the sequencer (128-step patterns, conditions, ratchets, chords, parameter locks, live recording), scenes and morph, modulators including SEQ, macros, TEMP with fade, main recording |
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
| More than 24,000 host checks: parsing, panel map, units, tunings, every device stable with random settings, lane rules and budget, scenes and morph, files, the app's views and gestures, a monochrome screen in every view | The three panel probes: encoder direction, PAD BANK lights on CC 57–64, the pad-colour index |
| A 20-second scripted session through every view, with audio | Real CPU cost on four Cortex-A55 cores (on this desktop the default project uses ~9% of one core) |
| | Whether the speaker and amp need ALSA mixer settings after the stock app stops |

## Not in this version

I built everything the views need. A few corners of the spec are simpler than it describes, or wait for the hardware:

- **RESONATOR** has 16 bands rather than 48, and **GRAINS** caps at 32 grains, until the CPU is measured.
- **Not yet:** USB audio, using the other cores for DSP, and SYNC OUT on the analogue jack. The first and last depend on what the unit's Linux offers, which the launcher writes to `launch.log`.

## Licence

MIT, like the rest of the repo. The screen fonts are baked from JetBrains Mono, under the SIL Open Font License 1.1. The panel's numbering comes from the community's reverse engineering, mainly [mpc-sample-lab](https://github.com/gospodindilly-ops/mpc-sample-lab) and [MPC Sample Secrets](https://c1t1zen1.github.io/MPC-Sample-Secrets/hacks.html). No code was copied from either.
