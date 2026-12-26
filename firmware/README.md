# MAGPIE firmware

This is MAGPIE itself: the whole design from [the spec](../docs/README.md), as one C++ program that replaces the MPC Sample's stock app while it runs. It covers all four tracks with their lanes, the eight sources, the four core effects, the 23 inserts, APX, every view, scenes, modulators, macros, step patterns, HELP, sample loading, recording, and project save and load.

> **Status: complete, and it starts and plays on a real MPC Sample.** It builds for the device, passes more than 24,000 host checks under sanitizers, and runs end to end in the simulator, which renders every screen and writes the audio to a WAV. Some things only a unit can show, like how close the busiest songs come to its limit. See [What's verified](#whats-verified-and-what-isnt).

> **Unofficial.** Running anything that isn't Akai's on an MPC Sample can void the warranty, and a root shell can damage the unit. MAGPIE never writes to flash: it runs from RAM and the stock app comes back when it exits. Back up your projects first.

## Download it

**[The newest release](https://github.com/thoughtgrain/magpie/releases)** has the zip for the SD card. Every test passed before it was made.

### The newest build

For what's changed since then, [a workflow](../.github/workflows/build.yml) builds it on every push to `main` that touches the firmware. Open the repo's **Actions** tab, pick the latest **Build** run, and download `magpie-0.7-sd.zip` from **Artifacts** at the bottom. You need to be signed in to GitHub, and GitHub deletes artifacts after a while (90 days unless the repo says otherwise). To build again without changing anything, press **Run workflow**.

The tests run beside the build, not before it, because they take much longer. That means a zip can be there while the tests are still going: wait for the green tick before you put it on a card.

### Making a release

1. Write what's new in the main README under `### v0.7 · …`. For something longer at the top, add `releases/v0.7.md`.
2. Set `VERSION` in `firmware/Makefile`.
3. Run `make ready`. It's everything GitHub checks, so a problem turns up here first.
4. Push to `main`, and wait for the green tick on **Build**.
5. On GitHub: **Actions → Release → Run workflow**. This works from a phone too.

[That workflow](../.github/workflows/release.yml) builds the code and runs every test, and only then makes the tag and the release. If something fails there's no release, so nobody finds a page with no zip on it. It takes about 20 minutes.

Please don't draft the release by hand. It goes up straight away, before any test has run, and if one fails it stays there empty. If that's happened, fix the problem and run the workflow: it moves the tag to the new code and fills the release in. A release that already has its zip is left alone.

## Install it on a unit

`make package` builds `magpie-0.7-sd.zip`, laid out as the top of the SD card. One zip covers firmware 1.4, 1.3.0.12 and SampleBoot; `MAGPIE-README.txt` inside it has the steps for each.

On **firmware 1.4** it uses Akai's own Developer Mode and nothing else:

1. Turn on Developer Mode: SHIFT + pad 8 (MIDI CONFIG) → scroll to the bottom → Dev Enhancements (Beta) → B3 OK, then confirm Developer Mode.
2. Copy `autorun.sh`, `autorun/` and `MAGPIE/` to the top of the card.
3. Switch on. The stock app starts and asks to run the autorun script; choose Yes, and MAGPIE starts a few seconds later.

How that works: on 1.4 the stock app looks for `autorun.sh` at the root of the card, asks once per boot, and runs it through systemd while it carries on starting. MAGPIE's `autorun.sh` hands over to `autorun/autorun.sh`, which copies MAGPIE to RAM and queues it as its own systemd unit. That unit waits for the stock app to finish starting, stops it, runs MAGPIE, and starts the stock app again when MAGPIE exits or crashes. The 1.4 entry point comes from [EPICYCLE](https://github.com/tubedigga/EPICYCLE), which runs this way on 1.4; the launcher is MAGPIE's own.

On **1.3.0.12** the unit runs `autorun/autorun.sh` itself when `autorun/autorun.check` matches; the packager writes it. With [SampleBoot](https://github.com/pxcm/SampleBoot), the `autorun` folder goes into `autorun/mods/` renamed `MAGPIE`.

Put your samples in `MAGPIE/samples/` at the top of the card. Projects save to `MAGPIE/projects/`, presets to `MAGPIE/presets/`. Synths and effects of your own go in `MAGPIE/modules/` as `.syn` and `.efx` text files ([how to write one](../docs/13-modules.md)); a few examples are there already. Scala tunings go in `MAGPIE/tunings/` and wavetables in `MAGPIE/wavetables/`; both are in the MENU.

To leave, hold SHIFT + STOP for a second, or pick BACK TO AKAI'S OS in the MENU. What you were doing is kept as LAST-SESSION. If MAGPIE ever stops answering for a minute it leaves by itself, and the launcher starts the stock app again.

## Hear the screen

MAGPIE says what's on its screen over USB MIDI. Open [this page](https://thoughtgrain.github.io/magpie/listen/) in Chrome, Edge or Firefox, connect the unit, and press Connect. The page is `web/listen/`, and [Accessibility](../docs/09-accessibility.md#hearing-the-screen) has the details.

## Build

You need a C++20 compiler for the host, and zig (`pip install ziglang`) as the cross-compiler.

```sh
cd firmware
make test      # host build with ASan/UBSan; runs the tests
make sim       # scripted session: build/sim/*.png screens, session.wav audio, midi-out.txt
make tour      # every device with sound through it (build/tour), and the sequencer (build/seq)
make device    # build/device/magpie: one static AArch64 binary, nothing to install on the unit
make package   # build/package/magpie-0.7-sd.zip: the top of the SD card, for 1.4, 1.3 and SampleBoot
make web       # build/web: the same firmware in a browser, with the .syn/.efx editor
make params    # regenerate gen/devices.inc from docs/data/magpie-map.json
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
| `src/dsp/tuning.*` | The tuning tables, Scala .scl loading, and APX |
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
| Builds for AArch64 (static, ~2.5 MB), starts and plays on a real unit | |
| More than 24,000 host checks: parsing, panel map, units, tunings, every device stable with random settings, lane rules and budget, scenes and morph, files, the app's views and gestures, a monochrome screen in every view | The three panel probes: encoder direction, PAD BANK lights on CC 57–64, the pad-colour index |
| A 20-second scripted session through every view, with audio | Real CPU cost on four Cortex-A55 cores (on this desktop the default project uses ~9% of one core) |

## Not in this version

Everything the views need is built. A few corners of the spec are simpler than it describes, or wait for the hardware:

- **RESONATOR** has 16 bands rather than 48, and **GRAINS** caps at 32 grains, until the CPU is measured.
- **Not yet:** USB audio, using the other cores for DSP, and SYNC OUT on the analogue jack. The first and last depend on what the unit's Linux offers, which the launcher writes to `launch.log`.

## Licence

MIT, like the rest of the repo. The screen fonts are baked from JetBrains Mono, under the SIL Open Font License 1.1. The panel's numbering comes from the community's reverse engineering, mainly [mpc-sample-lab](https://github.com/gospodindilly-ops/mpc-sample-lab) and [MPC Sample Secrets](https://c1t1zen1.github.io/MPC-Sample-Secrets/hacks.html). No code was copied from either.
