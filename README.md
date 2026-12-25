# <img src="assets/magpie.svg" width="44" height="44" alt=""> MAGPIE

A sculpting-sampler firmware concept for the Akai MPC Sample, inspired with love for the [Torso S-4](https://torsoelectronics.com/).

**Walkthrough site:** https://thoughtgrain.github.io/chisel/ · **Docs:** https://thoughtgrain.github.io/chisel/spec/ · **Play it:** https://thoughtgrain.github.io/chisel/play/

![MAGPIE on an MPC Sample-style top panel: STRIKE voice page on the monochrome screen, pads lit in Track view](docs/img/magpie-device.png)

I own two S-4s, and if you like what this does, I recommend supporting Torso and getting the real thing. This is just my take on how those ideas could live on different hardware: four tracks, each a lane that starts as SOURCE → GRAINS → RESONATOR → DRIVE → ECHO, laid out by the MPC's own printed buttons.

The firmware is written and runs in the browser and a simulator, but hasn't been proven on a real unit yet. On Oct 28, 2026 Akai announced it's opening the MPC Sample to custom firmware, and this repo is where I'm working out what I'd build on it.

## What's new

- **It's MAGPIE now (Dec 2026).** This was called CHISEL. A magpie collects what catches its eye and carries it home, which is what a sampler does. [Cards and projects from CHISEL carry over](docs/11-building.md#from-chisel).
- **OTT, and EQ you can see (Dec 2026).** [OTT on the whole mix](docs/04-navigation.md#mix--mute), and every EQ shows the live sound behind its curve.
- **EQ and effect presets (Dec 2026).** The whole mix has [an EQ with presets](docs/04-navigation.md#mix--mute) to start from and change. Every sound has an EQ page, one for each of STRIKE's drums, and every effect has presets: 179 of them.
- **A whole track (Dec 2026).** [A song from an empty project](docs/16-a-whole-track.md), press by press, with a recording at each stage: slow, open, and led by the bass, with drums that are held and leaned on. Making it is also where 22 scales, sounds sorted by kind, 40 more presets and drum beats from GEN came from.
- **Hear the screen (Dec 2026).** MAGPIE describes its own screen in words, over USB, for [a page that reads them aloud](https://thoughtgrain.github.io/chisel/listen/). There's also large text and an adjustable pad touch.
- **Write your own (Dec 2026).** A synth or an effect can be a text file on the SD card. There's [a tutorial for each](docs/14-tutorial-synth.md) that assumes no coding or maths, [a reference](docs/13-modules.md), and a [playable MAGPIE](https://thoughtgrain.github.io/chisel/play/) in the browser to try them in.
- **Envelopes, presets and LEAN (Dec 2026).** Every synth has the same ENVELOPE page, with eight kinds to pick from and the sound drawn behind it. There are 200 presets. Leaning on a pad can open a filter, feed an echo, or bring in a second sound beside the first.
- **v0.4: lanes, effects and wavetable synths.** Each track's chain is now a lane you can reorder, with up to 2 added effects from a 23-effect library (filters, EQs, chorus, flanger, gate, transient shaper, comp, crush, delays, reverbs and more). Two new synths, **WAVETABLE** and **SWARM**, bring animated and detuned wavetables with noise and APX, and a **STRETCH** source time-stretches and pitch-shifts loops. COPY moved to SHIFT + ERASE, where it's printed. Every device has a DSP cost and the screen shows the total.
- **Sequencer (Dec 2026):** 64-step patterns per track with probability, conditions, micro-timing, ratchets, chords and parameter locks on any device, live and motion recording, a SEQ modulator, and TEMP FADE. Every insert and sample engine also draws its own picture.
- **The firmware (Dec 2026):** all of MAGPIE is built in [`firmware/`](firmware/): every view, device, effect, APX, scenes, modulators, projects, and a SampleBoot package. It builds for the device and passes 1,322 checks, but hasn't run on a unit yet. MIT licensed.
- **Building it (Dec 2026):** a new chapter, [11 · Building it](docs/11-building.md), turns the community's research (via [MPC Sample Secrets](https://github.com/c1t1zen1/MPC-Sample-Secrets)) into a plan: the real hardware, how MAGPIE runs from RAM without flashing, SampleBoot for players, and a build order.
- **v0.3: plain names.** Every stage and device is named for what it does: SOURCE → GRAINS → RESONATOR → DRIVE → ECHO, with STREAM, LOOPER, SAMPLER, STRIKE and LATTICE in the source slot.
- **v0.2: S-4 navigation, instruments and APX.**
  - **S-4 navigation.** Track, Scene, Perform, Mod and Mix work like the S-4's views, and each sits on the MPC button whose label fits: SAMPLE, SEQ, PAD FX, KNOB FX, MUTE.
  - **8-parameter pages on four controls.** K1, K2, K3 and the ENCODER edit one row of an S-4 page; −/+ switch rows.
  - **STRIKE**, an 8-voice drum synth, and **LATTICE**, a multi-model synth (FM, SOFT, KEYS, PLUCK) on microtonal tuning tables, as instruments in the source slot.
  - **APX** on both: one parameter that gives every key a fixed, random tone of its own, then adds glitches. It's per voice on STRIKE.
  - **Monochrome screen**, soft white on black, like an Elektron box.

## What's here

| Path | What it is |
| --- | --- |
| [`docs/`](docs/README.md) | The design spec, one chapter per topic |
| [`docs/data/magpie-map.json`](docs/data/magpie-map.json) | The single source of truth: labels, screens, devices, APX. The site reads it at runtime |
| [`tools/build_map.py`](tools/build_map.py) | Generates the JSON; edit tables here |
| [`index.html`](index.html), [`assets/`](assets/) | The walkthrough site: static HTML, CSS and JS, no build step. Also on `gh-pages` |
| [`firmware/`](firmware/) | MAGPIE itself, in C++: the complete firmware. `make test`, `make sim`, `make device`, `make package`. See [`firmware/README.md`](firmware/README.md) |
| `play/` on `gh-pages` | The firmware built for the browser (`make web`), with a box for writing `.syn` and `.efx` files |
| [`site/`](site/) | The docs site: Astro + Starlight. `npm run build` copies `docs/*.md` in and builds to `site/dist`, which goes to `spec/` on `gh-pages` |

## The rules

The printed label wins. It starts with one sound. The ENCODER is the cursor, and the pads are shortcuts. Hands are part of the sound. You can get out of anything. The screen is monochrome, and red only means recording. Nothing is only visual. You can add to it yourself. [Concept](docs/01-concept.md) has the why.

## Running the site locally

The site loads `docs/data/magpie-map.json` with `fetch`, so open it through a local server rather than straight from disk:

```sh
python3 -m http.server 8000
# then open http://localhost:8000
```

## Status

Built, and not proven on hardware yet. The open questions are mostly about Akai's firmware SDK. See [docs/10-open-questions.md](docs/10-open-questions.md).

## Disclaimer

MAGPIE is an independent concept. It isn't affiliated with or endorsed by Akai Professional or Torso Electronics. MPC is a trademark of inMusic Brands; S-4 is a product of Torso Electronics.

## Licence

MIT, see [LICENSE](LICENSE). The bundled screen fonts are JetBrains Mono under the SIL Open Font License 1.1.
