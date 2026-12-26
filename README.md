# <img src="assets/magpie.svg" width="44" height="44" alt=""> MAGPIE

A sculpting synth and sampler firmware concept for the Akai MPC Sample, inspired with love for the [Torso S-4](https://torsoelectronics.com/).

**Walkthrough site:** https://thoughtgrain.github.io/magpie/ · **Docs:** https://thoughtgrain.github.io/magpie/spec/ · **Play it:** https://thoughtgrain.github.io/magpie/play/ · **Download:** [the newest release](https://github.com/thoughtgrain/magpie/releases)

![MAGPIE on an MPC Sample-style top panel: STRIKE voice page on the monochrome screen, pads lit in Track view](docs/img/magpie-device.png)

It has four tracks, each a sound with up to four effects after it, laid out by the MPC's own printed buttons.

The firmware runs on a real unit, and in the browser. On Oct 28, 2026 Akai announced it's opening the MPC Sample to custom firmware, and this repo is a working answer to what that could be.

## What's new

### v0.7.3 · December 26, 2026

**Songs**

- The three songs on the card are named for the music they are. **DOWNTEMPO** was WHOLE-TRACK, **BREAK TECHNO** was BREAK-IN, and **JAZZ BLUES** was BLUE MAGPIE. Nothing in them has changed, and your own projects aren't touched.

**Fixed**

- **Accented drums:** A hard hit was already at full, so accenting it had nothing left to add, and the kit's compressor flattened the rest. Pads 9–16 now add a small step on top, however hard you hit. ACCENT, on STRIKE's second page, sets how much.

### v0.7.2 · December 26, 2026

**New**

- **[TONEWHEEL](docs/20-blue-magpie.md#3-the-organ-that-wasnt-there), an organ:** nine bars, a pluck, and chords that lock together. **ROTARY** is the spinning speaker to go with it.
- **[UPRIGHT](docs/20-blue-magpie.md#2-a-bass-made-of-wood), a double bass:** a string, a finger and a big wooden box. It's what WOODEN BASS uses now.
- **[Drums from text files](docs/13-modules.md#one-drum):** swap any one of STRIKE's drums for your own. **SHAKER** and **SWISH**, a wire brush, are there to start from.
- **[LIMIT](docs/04-navigation.md#mix--mute):** how early the output starts to round things off, on the last page of MIX.
- **[Your own chains](docs/04-navigation.md#effects--knob-fx):** SAVE THIS CHAIN, name it, and it's there on every track and in every project.
- **[JAZZ BLUES](docs/20-blue-magpie.md):** a slow song made with all of it, press by press, and on the card to take apart.

**Changed**

- The pad of the scene you're in puts its sound and mix back, so it asks first. Press again to undo your changes, or tap an empty pad to keep them as a new scene.
- A song part that stays on the same scene keeps what you've changed.
- A track can have four effects, up from three.
- Song parts can be 3, 6, 12 or 24 bars too.
- ROOM has a simpler picture.

**Fixed**

- **Rough chords:** The last step before the output rounded every sound off, however quiet. On one note you wouldn't notice, but several at once turned gritty. In a new project it now leaves the sound alone until it's nearly full.
- **Lost changes in a song:** When the next part of a song used the same scene, the scene was loaded again and undid what you'd changed. Now it carries on.
- **Captured solos:** Capture could only make patterns of certain lengths, so a twelve-bar solo came out as sixteen, with four empty bars. Now twelve stays twelve.

### v0.7 · December 25, 2026

**New**

- **[Capture](docs/04-navigation.md#steps--seq):** play something good without recording, then SEQ + LOOP turns it into steps.
- **[Steps you can read](docs/04-navigation.md#steps--seq):** the title says what's on a step, a synth's steps show the tune, and drums have their names. NOTE, SOUND and VALUES are tabs with the same sixteen steps, and long patterns have a strip along the top.
- **[Pad effects](docs/04-navigation.md#perform--pad-fx) on any track:** the PAD FX pads bring their own effects while you hold them. Five sets to choose from: CLASSIC, DUB, GLITCH, LO-FI and SPACE.
- **[Chains](docs/04-navigation.md#effects--knob-fx):** two or three effects at once, set up to work together. Twelve of them, yours to change after.
- **Scenes from anywhere:** hold SEQ and tap a pad.
- **Song:** [loop one part](docs/04-navigation.md#scenes--seq-seq), start from any part, and see how much is left.
- **Names:** for projects and your presets.

**Changed**

- New tracks start with no effects, and three is the most. Projects you've already made keep every effect they had and sound the same. NEW TRACKS in the METRONOME page brings back the old four.
- While it plays, the steps on the pads follow the music.
- In PERFORM, B3 is SETS. RESET moved to SHIFT + B3.
- PAD BANK onto an empty track goes to its sound first.

**Fixed**

- **Clicks and gaps:** Sound was made only just in time. When the unit was busy with the screen or the card, a moment of it could be late. Now a little is always ready in advance.
- **Stuck pads:** If the arp went on or off while you held a pad, as changing scene can make it do, the note lost track of your finger and kept playing. Now it always ends when you let go.
- **Long lists:** With a track's effects showing above it, a list's last line was hidden behind the settings. Now it's in view.

### v0.6 · December 25, 2026

**New**

- **Your own samples on STRIKE:** any drum can be [a sample](docs/08-instruments.md#your-own-samples), and holding, leaning, rolling and everything else about it works the same.
- **Tape to kit:** a loop [cut at its hits](docs/04-navigation.md#tape-to-kit) onto the drums, with steps that play it.
- **Sound to file:** a synth and all its effects, [as one light instrument](docs/04-navigation.md#sound-to-file).
- **Four slicers:** [SLICER](docs/08-instruments.md#slicer-shuffle-mosaic-and-crumbs) puts a loop's hits on the pads, SHUFFLE rearranges it in time, MOSAIC sorts it by sound, and CRUMBS plays it as grains. They come with 81 presets, and a loop on the tape goes straight in.
- **[BREAK TECHNO](docs/19-break-in.md):** a techno track made with them, press by press, and on the card to take apart.
- **Export:** the song [as files, without playing it](docs/04-navigation.md#exporting-without-the-sound).
- **Stems:** each track to [a file of its own](docs/04-navigation.md#recording-a-song-and-stems), with the mix's EQ, OTT and compressor or without.
- **Autosave:** if the battery runs out, [carry on where you were](docs/04-navigation.md#keeping-your-work).
- **POWER** switches the unit off, and keeps your session first.
- **DOWNTEMPO**, [the song from the docs](docs/16-a-whole-track.md), is on the card to play and take apart.

**Fixed**

- **Hiss from DRIFT:** DRIFT is meant to wander slowly in pitch. On WAVETABLE, SWARM and LATTICE it jumped far too fast, and that's heard as hiss. Now it drifts.
- **LATTICE turning to noise:** With MORPH up, a bright FM sound fed back into itself until it stopped being a note. The feedback is now held at a level that stays in tune.
- **Long recordings:** A recording that reached the eight-minute limit stopped and could be lost. Now it's saved, and the song plays on.

### v0.5 · December 6, 2026

The design became an instrument: a complete firmware that runs from the SD card, and in a browser.

**New**

- **Sequencer:** up to 8 bars a track, [locks on any setting](docs/04-navigation.md), chance, conditions, ratchets, chords and 22 scales. GEN writes parts, and every track has an arp.
- **Pressure:** TOUCH changes a held note, 2ND brings in another sound, and LEAN moves the effects.
- **Tape, scenes and SONG:** loop what a track just played, give each section its own sounds, and put the sections in order.
- **EQ and OTT:** on every sound and drum, and [on the whole mix](docs/04-navigation.md#mix--mute) with presets.
- **Presets:** 222 sounds sorted by kind, and 187 for the effects.
- **Envelopes:** eight kinds, with the sound drawn behind them.
- **Your own files:** synths and effects as [text files](docs/13-modules.md), with any number of samples in them, pictures of their own and [a tutorial for each](docs/14-tutorial-synth.md). Two are built in and explained line by line: [PHASE BEND](docs/17-phase-bend.md) and [DUCK ECHO](docs/18-duck-echo.md). Scala tunings and wavetables load from the card too.
- **Access:** the screen [read aloud over USB](https://thoughtgrain.github.io/magpie/listen/), large text, a lighter pad touch, and a MENU of every shortcut.
- **[A downtempo track](docs/16-a-whole-track.md):** a song from an empty project, press by press, with recordings.

**Changed**

- A new project starts with one drum beat and three empty tracks.
- Settings come three at a time on K1–K3, with SHIFT for the next three.
- Pads play and knobs turn settings. Getting around is on the buttons and the ENCODER.
- Red only means recording.
- It used to be called CHISEL. [Cards and projects carry over](docs/11-building.md#from-chisel).

### v0.4 · design, December 5, 2026

- **New:** reorderable lanes with up to 2 added effects from a library of 23, the WAVETABLE and SWARM synths, the STRETCH source, and HELP.
- **Changed:** COPY moved to SHIFT + ERASE, where it's printed.

### v0.3 · design, December 4, 2026

- **Changed:** plain names. Every stage and device is called what it does.

### v0.2 · design, December 3, 2026

- **New:** the STRIKE drum synth, the LATTICE microtonal synth, APX on both, and the monochrome screen.
- **Changed:** the views sit on the MPC's own printed buttons.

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
