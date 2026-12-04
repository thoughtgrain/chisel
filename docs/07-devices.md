# 07 · Devices

Every device has up to 2 pages of 8 parameters, laid out in 2 rows of 4 like the S-4's pages. **K1, K2, K3** and the **ENCODER** edit the active row; **−/+** switch rows; **B1/B2** (or tapping the device pad again) switch pages; **B3** opens the slot's device list.

The S-4 devices keep the S-4's parameter sets and names, so the model carries over. STRIKE and LATTICE are CHISEL's own and are covered in depth in [STRIKE and LATTICE](08-strike-and-lattice.md).

> These tables are generated from [`data/chisel-map.json`](data/chisel-map.json). Values shown are the defaults the walkthrough site uses.

## Material

### DISC

Sample playback streamed from disk, with sync, stretch or free tempo.

| Page | Row | K1 | K2 | K3 | ENCODER |
| --- | --- | --- | --- | --- | --- |
| 1 | 1 | SPEED `1.00` | PITCH `+0` | TEMPO `SYNC` | START `0.00` |
| 1 | 2 | LENGTH `1/1` | OFFSET `0` | XFADE `8` | — |
| 2 | 1 | GLIDE `0` | LEVEL `0.0` | SOS `0` | DENSITY `100` |

**Action pads:** △ LOAD · □ FREEZE · ⬡ REVERSE · ○ RECORD

### TAPE

A virtual tape loop with a 30-second buffer: record, overdub, varispeed.

| Page | Row | K1 | K2 | K3 | ENCODER |
| --- | --- | --- | --- | --- | --- |
| 1 | 1 | SPEED `1.00` | ROTATE `0` | LENGTH `4/1` | LEVEL `0.0` |
| 1 | 2 | SOS `+0` | XFADE `8` | — | — |

**Action pads:** △ LOAD · □ REVERSE · ⬡ MONITOR · ○ REC/OVDB

### POLY

An 8-voice sampler played from Keys or MIDI.

| Page | Row | K1 | K2 | K3 | ENCODER |
| --- | --- | --- | --- | --- | --- |
| 1 | 1 | PITCH `+0` | START `0.00` | LENGTH `100` | LEVEL `0.0` |
| 1 | 2 | LOOP `OFF` | XFADE `8` | — | — |
| 2 | 1 | ATTACK `2` | DECAY `400` | SUSTAIN `70` | CURVE `0` |
| 2 | 2 | VELOCITY `50` | FLT AMT `0` | FLT SHP `LP` | — |

**Action pads:** △ LOAD · □ LOOPMODE · ⬡ — · ○ TRIG

### STRIKE *(new in CHISEL)*

An 8-voice drum synth. Page 1 edits the selected voice, including its own APX amount; page 2 is the whole kit, where APX ALL offsets every voice at once. Program it from the pads in Keys or Step edit.

| Page | Row | K1 | K2 | K3 | ENCODER |
| --- | --- | --- | --- | --- | --- |
| 1 | 1 | VOICE `1 BD` | MODEL `ANALOG` | TUNE `+0` | DECAY `420` |
| 1 | 2 | TONE `38` | SNAP `55` | LEVEL `0.0` | APX `18` |
| 2 | 1 | ACCENT `40` | APX ALL `+0` | SWING `54` | RATCHET `OFF` |
| 2 | 2 | CHOKE `HATS` | DRIVE `20` | COMP `25` | KIT LVL `0.0` |

**Action pads:** △ VOICE · □ STEP · ⬡ FILL · ○ TRIG

### LATTICE *(new in CHISEL)*

A flexible 8-voice synth with four models (FM, SOFT, KEYS, PLUCK) built on microtonal tuning tables. Page 1 is the sound, with APX on the ENCODER; page 2 is the tuning.

| Page | Row | K1 | K2 | K3 | ENCODER |
| --- | --- | --- | --- | --- | --- |
| 1 | 1 | MODEL `FM` | TIMBRE `2.00` | COLOR `45` | MORPH `20` |
| 1 | 2 | ATTACK `3` | DECAY `600` | RELEASE `900` | APX `30` |
| 2 | 1 | TUNING `19-EDO` | ROOT `C` | DRIFT `12` | DETUNE `6` |
| 2 | 2 | GLIDE `0` | VOICES `8` | VELOCITY `60` | LEVEL `0.0` |

**Action pads:** △ MODEL · □ TUNING · ⬡ HOLD · ○ TRIG

## Granular

### MOSAIC

Granular processing with up to 64 grains over a 4-second buffer.

| Page | Row | K1 | K2 | K3 | ENCODER |
| --- | --- | --- | --- | --- | --- |
| 1 | 1 | PITCH `+0` | RATE `1/16` | SIZE `42` | CONTOUR `50` |
| 1 | 2 | SCAN `STRTCH` | SPRAY `20` | PATTERN `0` | WET `60` |
| 2 | 1 | R.PITCH `0` | R.RATE `15` | R.SIZE `10` | R.AMP `20` |
| 2 | 2 | R.REV `0` | FEEDBACK `0` | — | — |

**Action pads:** △ LOCK · □ — · ⬡ — · ○ —

## Filter

### RING

A 48-band resonant filterbank.

| Page | Row | K1 | K2 | K3 | ENCODER |
| --- | --- | --- | --- | --- | --- |
| 1 | 1 | CUTOFF `2.4k` | RESO `61` | DECAY `40` | PITCH `+0` |
| 1 | 2 | SLOPE `50` | TONE `0` | SCALE `MINOR` | WET `100` |
| 2 | 1 | WAVES `0` | NOISE `0` | TILT `0` | DETUNE `0` |
| 2 | 2 | WAVES R `1/4` | NOISE R `1/8` | — | — |

**Action pads:** △ — · □ — · ⬡ — · ○ —

## Color

### DEFORM

Dual-band distortion with compression, crushing and noise.

| Page | Row | K1 | K2 | K3 | ENCODER |
| --- | --- | --- | --- | --- | --- |
| 1 | 1 | DRIVE `35` | COMPRESS `20` | CRUSH `0` | TILT `MID` |
| 1 | 2 | NOISE `0` | N.DECAY `40` | N.TONE `50` | WET `100` |

**Action pads:** △ — · □ — · ⬡ — · ○ —

## Space

### VAST

Delay and reverb, with freeze.

| Page | Row | K1 | K2 | K3 | ENCODER |
| --- | --- | --- | --- | --- | --- |
| 1 | 1 | DELAY `25` | TIME `3/16` | REVERB `30` | SIZE `70` |
| 1 | 2 | FEEDBACK `45` | SPREAD `PING` | TONE `0` | DECAY `60` |

**Action pads:** △ CLEAR · □ — · ⬡ — · ○ FREEZE
