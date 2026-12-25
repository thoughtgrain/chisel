#!/usr/bin/env python3
"""Build docs/data/magpie-map.json, the single source of truth for MAGPIE.

The walkthrough site reads this file at runtime, and the docs describe it,
so edit the tables here and re-run:

    python3 tools/build_map.py

Conventions
- Pads: pad 1 is bottom-left, pad 16 top-right (MPC numbering).
- Pad grids are written top row first (pads 13-16), the way you see the hardware.
- A device page is 8 parameters in 2 rows of 4. Each parameter is
  [label, default display value, default position 0..1].
  K1, K2, K3 and the ENCODER edit the 4 parameters of the active row.
- Screen labels are at most 8 characters, so they fit a 320 px wide panel.
"""
import json
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "docs" / "data" / "magpie-map.json"

# ---------------------------------------------------------------- tracks
# The S-4 identifies tracks and modulators by its action-button shapes.
# Pad colors follow those shapes; the screen stays monochrome.
TRACKS = [
    {"id": "t1", "number": 1, "shape": "triangle", "glyph": "△", "pad": "#56B4E9"},
    {"id": "t2", "number": 2, "shape": "square",   "glyph": "□", "pad": "#F0E442"},
    {"id": "t3", "number": 3, "shape": "hexagon",  "glyph": "⬡", "pad": "#009E73"},
    {"id": "t4", "number": 4, "shape": "circle",   "glyph": "○", "pad": "#CC79A7"},
]
ACTION_GLYPHS = ["△", "□", "⬡", "○"]

SCREEN = {
    "assumedResolution": [320, 240],
    "palette": {"background": "#0A0A0A", "ink": "#E9E6DC", "dim": 0.66, "faint": 0.22},
    "monochrome": True,
    "zones": [
        {"id": "status", "height": 20, "holds": "track shape + number, view, device, page n/2, tempo, output meter"},
        {"id": "bLabels", "height": 20, "holds": "what B1, B2, B3 do right now (the buttons sit directly above the display)"},
        {"id": "visual", "height": 90, "holds": "device picture, line-drawn"},
        {"id": "params", "height": 90, "holds": "2 rows x 4 parameters; the active row is inverted; column 4 is the ENCODER"},
        {"id": "actions", "height": 20, "holds": "what the 4 bottom-row pads do (the S-4's action buttons)"},
    ],
    "minType": {"value": 18, "label": 11},
    "maxChars": {"label": 8, "value": 6},
    "minContrast": 7,
}


def page(*rows):
    """Two rows of four. Missing slots become empty."""
    out = []
    for r in rows:
        r = list(r) + [None] * (4 - len(r))
        out.append([p if p is None else list(p) for p in r])
    while len(out) < 2:
        out.append([None] * 4)
    return out


# --------------------------------------------------------------- devices
# Core devices follow the parameter shapes of the sculpting sampler that
# inspired MAGPIE, under MAGPIE's own plain names. STRIKE and LATTICE are
# MAGPIE's instruments and fit the same 2 pages x 8 parameter shape.
DEVICES = [
    # ---------------- SOURCE
    {"id": "stream", "slot": "source", "name": "STREAM", "kind": "core",
     "what": "Sample playback streamed from disk, with sync, stretch or free tempo.",
     "visual": "wave",
     "pages": [page([("SPEED", "1.00", .5), ("PITCH", "+0", .5), ("TEMPO", "SYNC", .2), ("START", "0.00", 0)],
                    [("LENGTH", "1/1", .6), ("OFFSET", "0", .5), ("XFADE", "8", .1)]),
               page([("GLIDE", "0", 0), ("LEVEL", "0.0", .8), ("SOS", "0", .5), ("DENSITY", "100", 1)])],
     "actions": ["LOAD", "FREEZE", "REVERSE", "RECORD"]},
    {"id": "looper", "slot": "source", "name": "LOOPER", "kind": "core",
     "what": "A virtual tape loop: record, overdub, varispeed. TAPE sets the longest a loop can be, from a second to 6 minutes. LENGTH is in bars at the tempo, or FREE: press REC again to close the loop. A loaded file keeps its first TAPE seconds.",
     "visual": "reel",
     "pages": [page([("SPEED", "1.00", .5), ("ROTATE", "0", 0), ("LENGTH", "4/1", .7), ("LEVEL", "0.0", .8)],
                    [("SOS", "+0", .5), ("XFADE", "8", .1), ("TAPE", "30", .3)]),
               page()],
     "actions": ["LOAD", "REVERSE", "MONITOR", "REC/OVDB"]},
    {"id": "sampler", "slot": "source", "name": "SAMPLER", "kind": "core",
     "what": "An 8-voice sampler played from Keys or MIDI.",
     "visual": "wave",
     "pages": [page([("PITCH", "+0", .5), ("START", "0.00", 0), ("LENGTH", "100", 1), ("LEVEL", "0.0", .8)],
                    [("LOOP", "OFF", 0), ("XFADE", "8", .1)]),
               page([("ATTACK", "2", .02), ("DECAY", "400", .4), ("SUSTAIN", "70", .7), ("CURVE", "0", .5)],
                    [("VELOCITY", "50", .5), ("FLT AMT", "0", .5), ("FLT SHP", "LP", .2)]),
               page([("RELEASE", "400", 0.5), ("ENVELOPE", "ADSR", 0)])],
     "actions": ["LOAD", "LOOPMODE", "—", "TRIG"]},
    {"id": "stretch", "slot": "source", "name": "STRETCH", "kind": "core",
     "what": "Time-stretch and pitch-shift for samples and loops: lock a loop to the tempo, or stretch it free for sound design, smearing it into a pad.",
     "visual": "wave",
     "pages": [page([("TEMPO", "SYNC", .2), ("STRETCH", "1.00", .5), ("PITCH", "+0", .5), ("FORMANT", "+0", .5)],
                    [("GRAIN", "40", .4), ("SMEAR", "20", .2), ("START", "0.00", 0), ("LEVEL", "0.0", .8)]),
               page([("LENGTH", "1/1", .6), ("LOOP", "ON", 1), ("XFADE", "8", .1), ("RANDOM", "0", 0)],
                    [("TRANSNT", "KEEP", 1), ("STEREO", "100", 1), None, None])],
     "actions": ["LOAD", "FREEZE", "REVERSE", "TRIG"]},
    {"id": "slicer", "slot": "source", "name": "SLICER", "kind": "instrument",
     "what": "Cuts a sample at its hits, or into equal pieces, and puts them on the pads in order. Each piece plays at its own speed, whatever the tempo, and FILL covers the gaps a slower song leaves.",
     "visual": "slices",
     "pages": [page([("SLICES", "HITS", 0), ("SENSE", "70", .7), ("PITCH", "+0", .5), ("PLAY", "SLICE", 0)],
                    [("LEVEL", "0.0", .8), ("FILL", "OFF", 0), ("ATTACK", "0", 0), ("SMOOTH", "8", .2)]),
               page([("CHOKE", "ONE", 0), ("REVERSE", "0", 0), ("VELOCITY", "50", .5), ("MOVE", "+0", .5)])],
     "actions": ["LOAD", "REVERSE", "—", "TRIG"]},
    {"id": "shuffle", "slot": "source", "name": "SHUFFLE", "kind": "instrument",
     "what": "Plays a loop in time and keeps rearranging it. Swaps, repeats, backwards pieces and gaps each have their own amount, and the same SEED always gives the same shuffle. Hold a pad to stick on that piece, and lean to make it stutter faster.",
     "visual": "slices",
     "pages": [page([("SWAP", "30", .3), ("REPEAT", "15", .15), ("REVERSE", "10", .1), ("SKIP", "5", .05)],
                    [("LEVEL", "0.0", .8), ("SEED", "1", 0), ("PIECES", "16", .5), ("BARS", "AUTO", 0)]),
               page([("KEEP", "FIRST", .3), ("EVERY", "4", .5), ("PITCH", "+0", .5), ("DROP", "0", 0)],
                    [("FILL", "RING", .3), ("SMOOTH", "8", .1), None, None])],
     "actions": ["LOAD", "NEW SEED", "AS IT WAS", "TRIG"]},
    {"id": "mosaic", "slot": "source", "name": "MOSAIC", "kind": "instrument",
     "what": "Cuts a sample into pieces and sorts them, so the pads run from the darkest piece to the brightest, or the quietest to the loudest. Hold one and it keeps finding others like it: a texture made out of any recording.",
     "visual": "slices",
     "pages": [page([("SORT", "BRIGHT", 0), ("SPREAD", "20", .2), ("RATE", "1/16", .3), ("SIZE", "60", .6)],
                    [("LEVEL", "0.0", .8), ("PITCH", "+0", .5), ("SCATTER", "0", 0), ("REVERSE", "0", 0)]),
               page([("SENSE", "70", .7), ("WIDTH", "60", .6), ("ATTACK", "2", 0), ("FADE", "60", .4)],
                    [("VELOCITY", "50", .5), None, None, None])],
     "actions": ["LOAD", "—", "—", "TRIG"]},
    {"id": "crumbs", "slot": "source", "name": "CRUMBS", "kind": "instrument",
     "what": "A granular slicer: each pad is a piece, played as a stream of tiny grains, so how long it lasts and how high it sounds are separate. Slow a snare to a crawl, freeze it, run it backwards, or let the grains stray into the pieces beside it.",
     "visual": "slices",
     "pages": [page([("SPEED", "+50", .625), ("GRAIN", "80", .2), ("SPRAY", "10", .1), ("PITCH", "+0", .5)],
                    [("LEVEL", "0.0", .8), ("SMOOTH", "60", .6), ("AT ONCE", "4", .4), ("DRIFT", "0", 0)]),
               page([("SLICES", "HITS", 0), ("SENSE", "70", .7), ("PLAY", "HELD", .5), ("REVERSE", "0", 0)],
                    [("WIDTH", "30", .3), ("ATTACK", "0", 0), ("FADE", "120", .3), ("VELOCITY", "50", .5)]),
               page([("STRAY", "0", 0), None, None, None], [None, None, None, None])],
     "actions": ["LOAD", "FREEZE", "—", "TRIG"]},
    {"id": "strike", "slot": "source", "name": "STRIKE", "kind": "instrument",
     "what": "An 8-voice drum synth. Page 1 edits the selected voice, including its own LEVEL and APX; the pages after it add TONE and SNAP, then the whole kit, where APX ALL offsets every voice at once. Program it from the pads in Keys or Step edit.",
     "visual": "voices",
     "pages": [page([("VOICE", "1 BD", 0), ("MODEL", "ANALOG", .2), ("TUNE", "+0", .5), ("DECAY", "420", .45)],
                    [("TONE", "38", .38), ("SNAP", "55", .55), ("LEVEL", "0.0", .8), ("APX", "18", .18)]),
               page([("ACCENT", "40", .4), ("APX ALL", "+0", .5), ("SWING", "54", .54), ("RATCHET", "OFF", 0)],
                    [("CHOKE", "HATS", .3), ("DRIVE", "20", .2), ("COMP", "25", .25), ("KIT LVL", "0.0", .8)])],
     "actions": ["VOICE", "STEP", "FILL", "TRIG"],
     "voices": [
         {"n": 1, "name": "BD", "models": ["ANALOG", "FM", "808", "SUB"]},
         {"n": 2, "name": "SD", "models": ["NOISE", "MODAL", "909", "BRUSH"]},
         {"n": 3, "name": "TOM", "models": ["MODAL", "FM", "CONGA"]},
         {"n": 4, "name": "RIM", "models": ["CLICK", "WOOD", "CLAVE"]},
         {"n": 5, "name": "HH C", "models": ["METAL", "NOISE", "FM"]},
         {"n": 6, "name": "HH O", "models": ["METAL", "NOISE", "FM"]},
         {"n": 7, "name": "CLAP", "models": ["BURST", "ROOM", "SNAP"]},
         {"n": 8, "name": "PERC", "models": ["ZAP", "COWBEL", "BELL", "GLITCH"]},
     ]},
    {"id": "lattice", "slot": "source", "name": "LATTICE", "kind": "instrument",
     "what": "A flexible 8-voice synth with four models (FM, SOFT, KEYS, PLUCK) built on microtonal tuning tables.",
     "visual": "tuning",
     "pages": [page([("MODEL", "FM", 0), ("TIMBRE", "2.00", .3), ("COLOR", "45", .45), ("MORPH", "20", .2)],
                    [("ATTACK", "3", .03), ("DECAY", "600", .5), ("RELEASE", "900", .55), ("APX", "30", .3)]),
               page([("TUNING", "12-TET", 0), ("ROOT", "C", 0), ("DRIFT", "12", .12), ("DETUNE", "6", .06)],
                    [("GLIDE", "0", 0), ("VOICES", "8", 1), ("VELOCITY", "60", .6), ("LEVEL", "0.0", .8)]),
               page([("SUSTAIN", "60", 0.6), ("ENVELOPE", "ADSR", 0)])],
     "actions": ["MODEL", "TUNING", "HOLD", "TRIG"],
     "models": {
         "FM":    {"TIMBRE": "operator ratio", "COLOR": "FM index", "MORPH": "feedback", "sound": "bells, glass, bass, electric pianos"},
         "SOFT":  {"TIMBRE": "wavetable position", "COLOR": "low-pass cutoff", "MORPH": "ensemble", "sound": "pads, strings, washes"},
         "KEYS":  {"TIMBRE": "hammer hardness", "COLOR": "tine / string body", "MORPH": "damper and release noise", "sound": "piano, EP, toy piano"},
         "PLUCK": {"TIMBRE": "exciter (noise to pick)", "COLOR": "damping", "MORPH": "body size / stretch", "sound": "guitar, harp, kalimba, koto"},
     },
     "tunings": ["12-TET", "JUST 5-LIMIT", "PYTHAGOREAN", "19-EDO", "22-EDO", "24-EDO", "31-EDO",
                 "BOHLEN-PIERCE", "PELOG", "SLENDRO", "HARMONIC 16", "USER .SCL"],
     # what the TUNING value cell shows (6 characters max)
     "tuningShort": ["12-TET", "JI-5", "PYTHAG", "19-EDO", "22-EDO", "24-EDO", "31-EDO",
                     "BP-13", "PELOG", "SLNDRO", "HARM16", "USER"]},
    {"id": "wavetable", "slot": "source", "name": "WAVETABLE", "kind": "instrument",
     "what": "An 8-voice synth with two wavetable oscillators. Each oscillator's position moves under one of 12 animations, and BLEND crossfades them. It uses LATTICE's tuning tables.",
     "visual": "wavetable",
     "pages": [page([("TABLE A", "GLASS", .1), ("POS A", "24", .24), ("TABLE B", "VOCAL", .5), ("POS B", "70", .7)],
                    [("BLEND", "40", .4), ("ANIMATE", "SPIRAL", .4), ("A.RATE", "1/4", .45), ("APX", "15", .15)]),
               page([("TUNING", "12-TET", 0), ("ROOT", "C", 0), ("DETUNE", "8", .08), ("OCTAVE", "+0", .5)],
                    [("ATTACK", "20", .2), ("DECAY", "800", .55), ("RELEASE", "1.2k", .6), ("LEVEL", "0.0", .8)]),
               page([("SUSTAIN", "65", 0.65), ("ENVELOPE", "ADSR", 0)])],
     "actions": ["TABLE", "TUNING", "HOLD", "TRIG"],
     "tables": ["GLASS", "VOCAL", "PULSE", "FORMNT", "BELL", "METAL", "ORGAN", "NOISE", "USER"],
     "animations": ["SCAN", "BOUNCE", "STEP", "DRIFT", "SPIRAL", "RANDOM", "WOBBLE", "SWEEP", "RISE", "FALL", "PULSE", "CHAOS"],
     "tunings": "lattice"},
    {"id": "swarm", "slot": "source", "name": "SWARM", "kind": "instrument",
     "what": "A thick synth built from a cluster of detuned wavetable oscillators around one main oscillator. SWARM sets how many, DETUNE how far apart, NOISE adds breath, and the animated position keeps the stack moving.",
     "visual": "swarm",
     "pages": [page([("TABLE", "PULSE", .2), ("POS", "35", .35), ("ANIMATE", "DRIFT", .3), ("A.RATE", "1/2", .4)],
                    [("SWARM", "9", .56), ("DETUNE", "28", .28), ("NOISE", "12", .12), ("APX", "20", .2)]),
               page([("TUNING", "12-TET", 0), ("ROOT", "C", 0), ("OCTAVE", "-1", .35), ("BLEND", "65", .65)],
                    [("PHASE M", "10", .1), ("RETRIG", "OFF", 0), ("RELEASE", "900", .55), ("LEVEL", "0.0", .8)]),
               page([("ATTACK", "10", .1), ("DECAY", "400", .5), ("SUSTAIN", "80", .8), ("ENVELOPE", "ADSR", 0)])],
     "actions": ["TABLE", "TUNING", "HOLD", "TRIG"],
     "tables": ["PULSE", "SAW", "GLASS", "VOCAL", "FORMNT", "METAL", "USER"],
     "animations": ["SCAN", "BOUNCE", "STEP", "DRIFT", "SPIRAL", "RANDOM", "WOBBLE", "SWEEP", "RISE", "FALL", "PULSE", "CHAOS"],
     "tunings": "lattice"},
    {"id": "empty", "slot": "source", "name": "EMPTY", "kind": "instrument",
     "what": "No sound yet. A new project has a sound on track 1 only; the other tracks start EMPTY, and tapping one of their pads, or B3 ENGINE on SOUND, picks a sound for it. Choosing EMPTY takes a track's sound away again.",
     "visual": "empty",
     "pages": [page()],
     "actions": ["—", "—", "—", "—"]},
    # ---------------- GRAINS
    {"id": "grains", "slot": "grains", "name": "GRAINS", "kind": "core",
     "what": "Granular processing with up to 32 grains over a 4-second buffer.",
     "visual": "buffer",
     "pages": [page([("PITCH", "+0", .5), ("RATE", "1/16", .5), ("SIZE", "42", .42), ("CONTOUR", "50", .5)],
                    [("SCAN", "STRTCH", .3), ("SPRAY", "20", .2), ("PATTERN", "0", 0), ("WET", "60", .6)]),
               page([("R.PITCH", "0", 0), ("R.RATE", "15", .15), ("R.SIZE", "10", .1), ("R.AMP", "20", .2)],
                    [("R.REV", "0", 0), ("FEEDBACK", "0", 0)])],
     "actions": ["LOCK", "—", "—", "—"]},
    # ---------------- RESONATOR
    {"id": "resonator", "slot": "resonator", "name": "RESONATOR", "kind": "core",
     "what": "A 16-band resonant filterbank.",
     "visual": "bands",
     "pages": [page([("CUTOFF", "2.4k", .61), ("RESO", "61", .61), ("DECAY", "40", .4), ("PITCH", "+0", .5)],
                    [("SLOPE", "50", .5), ("TONE", "0", .5), ("SCALE", "MINOR", .3), ("WET", "100", 1)]),
               page([("WAVES", "0", 0), ("NOISE", "0", 0), ("TILT", "0", .5), ("DETUNE", "0", 0)],
                    [("WAVES R", "1/4", .4), ("NOISE R", "1/8", .5)])],
     "actions": ["—", "—", "—", "—"]},
    # ---------------- DRIVE
    {"id": "drive", "slot": "drive", "name": "DRIVE", "kind": "core",
     "what": "Dual-band distortion with compression, crushing and noise.",
     "visual": "curve",
     "pages": [page([("DRIVE", "35", .35), ("COMPRESS", "20", .2), ("CRUSH", "0", 0), ("TILT", "MID", .5)],
                    [("NOISE", "0", 0), ("N.DECAY", "40", .4), ("N.TONE", "50", .5), ("WET", "100", 1)]),
               page()],
     "actions": ["—", "—", "—", "—"]},
    # ---------------- ECHO
    {"id": "echo", "slot": "echo", "name": "ECHO", "kind": "core",
     "what": "Delay and reverb, with freeze.",
     "visual": "decay",
     "pages": [page([("DELAY", "25", .25), ("TIME", "3/16", .4), ("REVERB", "30", .3), ("SIZE", "70", .7)],
                    [("FEEDBACK", "45", .45), ("SPREAD", "PING", .5), ("TONE", "0", .5), ("DECAY", "60", .6)]),
               page()],
     "actions": ["CLEAR", "—", "—", "FREEZE"]},
]
SLOTS = ["source", "grains", "resonator", "drive", "echo"]
CORE_EFFECTS = SLOTS[1:]


def fx(id_, name, group, what, cost, visual, row1, row2):
    return {"id": id_, "slot": "insert", "name": name, "kind": "insert", "group": group,
            "what": what, "cost": cost, "visual": visual,
            "pages": [page(row1, row2), page()], "actions": ["—", "—", "—", "—"]}


# Insert effects: up to 2 per track, anywhere after the source. The range
# covers the usual families of insert effect, under plain names.
EFFECTS = [
    # filters
    fx("filter", "FILTER", "Filter", "Multimode filter with its own envelope.", 1, "filter",
       [("TYPE", "LP", .1), ("CUTOFF", "1.2k", .55), ("RESO", "30", .3), ("DRIVE", "0", 0)],
       [("ENV AMT", "0", .5), ("ATTACK", "5", .05), ("DECAY", "200", .3), ("WET", "100", 1)]),
    fx("lowpass", "LOWPASS", "Filter", "Four-pole ladder lowpass, warm and resonant.", 1, "filter",
       [("CUTOFF", "800", .45), ("RESO", "45", .45), ("DRIVE", "20", .2), ("KEYTRK", "0", 0)],
       [("ENV AMT", "0", .5), ("ATTACK", "5", .05), ("DECAY", "200", .3), ("WET", "100", 1)]),
    fx("comb", "COMB", "Filter", "Comb filter, plus or minus polarity, for metallic and flanged tones.", 1, "comb",
       [("FREQ", "220", .4), ("FDBK", "60", .6), ("POLARITY", "+", 1), ("DAMP", "30", .3)],
       [("SPREAD", "10", .1), ("LFO AMT", "0", 0), ("LFO RATE", "1/4", .4), ("WET", "60", .6)]),
    fx("fold", "FOLD", "Filter", "Folds the waveform before a multimode filter and a drive stage, for extra harmonics and grit.", 2, "filter",
       [("CUTOFF", "1.0k", .5), ("RESO", "40", .4), ("FOLD", "30", .3), ("BIAS", "0", .5)],
       [("TONE", "0", .5), ("DRIVE", "10", .1), None, ("WET", "100", 1)]),
    # EQ
    fx("eq", "EQ", "EQ", "Three-band channel EQ with low and high cuts.", 1, "eq",
       [("LOW", "+0", .5), ("MID", "+0", .5), ("HIGH", "+0", .5), ("MID FRQ", "1.0k", .5)],
       [("LOW CUT", "20", 0), ("HI CUT", "20k", 1), None, ("GAIN", "0.0", .5)]),
    fx("paraeq", "PARA EQ", "EQ", "Two-band parametric EQ for surgical cuts and boosts.", 1, "eq",
       [("FREQ 1", "120", .2), ("GAIN 1", "+0", .5), ("FREQ 2", "2.5k", .65), ("GAIN 2", "+0", .5)],
       [("Q 1", "0.7", .3), ("Q 2", "0.7", .3), ("SHAPE 1", "BELL", .5), ("GAIN", "0.0", .5)]),
    # modulation
    fx("chorus", "CHORUS", "Modulation", "Wide stereo chorus.", 1, "mod",
       [("RATE", "0.5", .3), ("DEPTH", "40", .4), ("DELAY", "8", .3), ("SPREAD", "80", .8)],
       [("FDBK", "0", 0), ("VOICES", "3", .4), ("TONE", "0", .5), ("WET", "50", .5)]),
    fx("flanger", "FLANGER", "Modulation", "Flanger that can sweep endlessly up or down.", 1, "mod",
       [("RATE", "0.2", .2), ("DEPTH", "60", .6), ("FDBK", "50", .5), ("DIR", "UP", 1)],
       [("SPREAD", "50", .5), ("TONE", "0", .5), None, ("WET", "50", .5)]),
    fx("phaser", "PHASER", "Modulation", "Classic multi-stage phaser.", 1, "mod",
       [("RATE", "0.3", .3), ("DEPTH", "50", .5), ("FDBK", "40", .4), ("STAGES", "8", .5)],
       [("SPREAD", "30", .3), ("CENTER", "800", .45), None, ("WET", "50", .5)]),
    fx("wow", "WOW", "Modulation", "Tape wow and flutter with saturation and age.", 1, "mod",
       [("WOW", "30", .3), ("FLUTTER", "20", .2), ("SAT", "15", .15), ("AGE", "40", .4)],
       [("NOISE", "5", .05), ("TONE", "0", .5), None, ("WET", "100", 1)]),
    fx("pitch", "PITCH", "Modulation", "Granular pitch shifter with feedback for cascading octaves.", 2, "mod",
       [("TUNE", "+12", .75), ("FINE", "0", .5), ("WINDOW", "40", .4), ("FDBK", "0", 0)],
       [("SPREAD", "0", 0), ("TONE", "0", .5), None, ("WET", "50", .5)]),
    fx("shifter", "SHIFTER", "Modulation", "Frequency shifter for inharmonic, barber-pole sweeps.", 2, "mod",
       [("SHIFT", "+0", .5), ("SPREAD", "0", 0), ("FDBK", "0", 0), ("RATE", "OFF", 0)],
       [("DEPTH", "0", 0), ("TONE", "0", .5), None, ("WET", "100", 1)]),
    # dynamics
    fx("gate", "GATE", "Dynamics", "Rhythmic gate: chops the sound with a pattern you draw, synced to tempo.", 1, "gate",
       [("RATE", "1/16", .5), ("PATTERN", "P1", 0), ("DUTY", "50", .5), ("DEPTH", "100", 1)],
       [("SWING", "50", .5), ("SMOOTH", "10", .1), None, ("WET", "100", 1)]),
    fx("transient", "TRANSIENT", "Dynamics", "Transient shaper: more or less attack and sustain.", 1, "gate",
       [("ATTACK", "+30", .65), ("SUSTAIN", "-10", .45), ("SPEED", "50", .5), ("OUT", "0.0", .5)],
       [None, None, None, None]),
    fx("comp", "COMP", "Dynamics", "Compressor with a sidechain from any track.", 1, "comp",
       [("THRESH", "-18", .5), ("RATIO", "4:1", .4), ("ATTACK", "10", .2), ("RELEASE", "120", .3)],
       [("KNEE", "6", .3), ("MAKEUP", "+3", .55), ("SIDECH", "OFF", 0), ("MIX", "100", 1)]),
    # dirt
    fx("crush", "CRUSH", "Dirt", "Bit and rate reduction, dropouts, and a freeze buffer.", 1, "crush",
       [("BITS", "8", .5), ("RATE", "11k", .5), ("DROPOUT", "0", 0), ("FREEZE", "OFF", 0)],
       [("JITTER", "0", 0), ("NOISE", "0", 0), None, ("WET", "100", 1)]),
    fx("shaper", "SHAPER", "Dirt", "Waveshaping distortion with selectable curves.", 1, "curve",
       [("DRIVE", "40", .4), ("SHAPE", "TANH", .2), ("BIAS", "0", .5), ("TONE", "0", .5)],
       [("LOW CUT", "40", .1), ("HI CUT", "12k", .8), None, ("WET", "100", 1)]),
    # delay
    fx("delay", "DELAY", "Delay", "Clean stereo delay.", 1, "decay",
       [("TIME", "1/8", .4), ("FDBK", "40", .4), ("SPREAD", "PING", .5), ("TONE", "0", .5)],
       [("MOD", "0", 0), ("LOW CUT", "80", .15), ("HI CUT", "10k", .75), ("WET", "30", .3)]),
    fx("tapedly", "TAPE DLY", "Delay", "Saturating tape delay that warbles as it repeats.", 2, "decay",
       [("TIME", "3/16", .45), ("FDBK", "55", .55), ("SAT", "30", .3), ("WOW", "20", .2)],
       [("TONE", "-10", .4), ("AGE", "30", .3), None, ("WET", "30", .3)]),
    # reverb
    fx("room", "ROOM", "Reverb", "Small, dense room.", 2, "decay",
       [("SIZE", "30", .3), ("DECAY", "0.8", .2), ("DAMP", "40", .4), ("PRE DLY", "5", .05)],
       [("EARLY", "60", .6), ("WIDTH", "80", .8), None, ("WET", "25", .25)]),
    fx("plate", "PLATE", "Reverb", "Metallic plate after early digital and '90s units, from tight metal rooms to huge resonant spaces.", 2, "decay",
       [("SIZE", "50", .5), ("DECAY", "2.0", .35), ("DAMP", "20", .2), ("PRE DLY", "10", .1)],
       [("METAL", "40", .4), ("MOD", "15", .15), ("WIDTH", "100", 1), ("WET", "30", .3)]),
    fx("reverb", "REVERB", "Reverb", "Smooth hall reverb.", 3, "decay",
       [("SIZE", "70", .7), ("DECAY", "3.5", .45), ("DAMP", "30", .3), ("PRE DLY", "20", .2)],
       [("MOD", "20", .2), ("WIDTH", "100", 1), ("LOW CUT", "100", .15), ("WET", "30", .3)]),
    fx("ambient", "AMBIENT", "Reverb", "Enormous reverb with shimmer and freeze, for washes that never end.", 4, "decay",
       [("SIZE", "100", 1), ("DECAY", "20s", .85), ("SHIMMER", "30", .3), ("FREEZE", "OFF", 0)],
       [("MOD", "40", .4), ("DAMP", "20", .2), ("WIDTH", "100", 1), ("WET", "40", .4)]),
]

# Estimated cost of each source and core device, in percent of the DSP
# budget. Placeholders until profiled on hardware; a bypassed device costs 0.
COSTS = {"empty": 0, "stream": 3, "looper": 2, "sampler": 4, "stretch": 4, "slicer": 3, "shuffle": 3, "mosaic": 4, "crumbs": 5, "strike": 4, "lattice": 5, "wavetable": 5, "swarm": 7,
         "grains": 7, "resonator": 5, "drive": 2, "echo": 3}
for d in DEVICES:
    d["cost"] = COSTS[d["id"]]

# What the screen shows first. LEVEL is always SHIFT + K2 on the first page, and APX beside it on
# SHIFT + K3, whatever the engine. The pages above keep their own order, because saved projects
# count on it.
# EQ: a page on every sound, the same one, and one for each of STRIKE's drums. It's last here for
# the same reason, and comes before ENVELOPE on the screen.
for d in DEVICES:
    if d["slot"] == "source" and d["id"] != "empty":
        d["pages"].append(page([("EQ LOW", "+0", .5), ("EQ MID", "+0", .5), ("EQ HIGH", "+0", .5), ("LOW CUT", "20", 0)],
                               [("MID HZ", "1.0k", .5), ("HIGH CUT", "20k", 1), None, None]))

ORDER = {
    "stream": ["SPEED", "PITCH", "TEMPO", "START", "LEVEL", "LENGTH"],
    "looper": ["SPEED", "ROTATE", "LENGTH", "SOS", "LEVEL", "TAPE"],
    "sampler": ["PITCH", "START", "LENGTH", "LOOP", "LEVEL", "XFADE"],
    "stretch": ["TEMPO", "STRETCH", "PITCH", "FORMANT", "LEVEL", "GRAIN"],
    "slicer": ["SLICES", "SENSE", "PITCH", "PLAY", "LEVEL", "FILL"],
    "shuffle": ["SWAP", "REPEAT", "REVERSE", "SKIP", "LEVEL", "SEED"],
    "mosaic": ["SORT", "SPREAD", "RATE", "SIZE", "LEVEL", "PITCH"],
    "crumbs": ["SPEED", "GRAIN", "SPRAY", "PITCH", "LEVEL", "SMOOTH"],
    "strike": ["VOICE", "MODEL", "TUNE", "DECAY", "LEVEL", "APX", "TONE", "SNAP"],
    "lattice": ["MODEL", "TIMBRE", "COLOR", "MORPH", "LEVEL", "APX"],
    "wavetable": ["TABLE A", "POS A", "TABLE B", "POS B", "LEVEL", "APX", "BLEND"],
    "swarm": ["TABLE", "POS", "SWARM", "DETUNE", "LEVEL", "APX", "ANIMATE", "A.RATE"],
}
for d in DEVICES:
    if d["id"] in ORDER:
        d["order"] = ORDER[d["id"]]

LANE = {
    "maxSlots": 7,
    "maxInserts": 2,
    "defaultOrder": SLOTS,
    "rules": [
        "The source is always first.",
        "The four core effects (GRAINS, RESONATOR, DRIVE, ECHO) are always in the lane. They can be moved and bypassed, not removed.",
        "Up to 2 insert effects from the library can go anywhere after the source.",
        "A device keeps its settings, modulation and macro mappings when it moves.",
    ],
    "budget": {"unit": "percent of DSP", "limit": 100, "note": "costs are estimates until profiled"},
}

# APX: one parameter that walks a sound from clean to broken, in three stages that stack. On
# LATTICE, WAVETABLE and SWARM it's per patch; on STRIKE it's per voice, with APX ALL on the kit
# page offsetting every voice.
APX = {
    "range": [0, 100],
    "stages": [
        {"from": 0,  "to": 50,  "name": "TONE",   "lattice": "every key gets a pitch and a brightness of its own, random but always the same for that key", "strike": "every pad gets a pitch and a brightness of its own, always the same for that pad"},
        {"from": 50, "to": 75,  "name": "SLIPS",  "lattice": "now and then a moment of the note repeats", "strike": "now and then a hit repeats itself"},
        {"from": 75, "to": 100, "name": "GLITCH", "lattice": "quicker repeats, backwards pieces, half speed and dropouts", "strike": "bursts, backwards tails, half speed and dropouts"},
    ],
    "seed": "the key offsets never change; HOLD (the synths' third action pad) makes each key's glitches the same every time too",
}

# ------------------------------------------------------------ modulators
MODULATORS = {
    "groups": ["TRACK", "PERFORM", "SCENE", "MIX"],
    "perGroup": 4,
    "ids": ACTION_GLYPHS,
    "types": {
        "WAVE":   page([("RATE", "1/8", .55), ("AMOUNT", "38", .38), ("PHASE", "0", 0), ("OFFSET", "0", .5)],
                       [("SKEW", "50", .5), ("FOLD", "0", 0), ("CURVE", "SIN", 0), ("SPREAD", "0", 0)]),
        "RANDOM": page([("RATE", "1/16", .6), ("AMOUNT", "25", .25), ("PHASE", "0", 0), ("OFFSET", "0", .5)],
                       [("LENGTH", "8", .3), ("VARIANCE", "50", .5), ("SMOOTH", "20", .2), ("SPREAD", "0", 0)]),
        "FOLLOW": page([("DELAY", "0", 0), ("AMOUNT", "50", .5), ("RISE", "10", .1), ("FALL", "120", .3)],
                       [("INPUT", "TRACK", .4), ("FILTER", "OFF", 0), ("HOLD", "0", 0), ("SPREAD", "0", 0)]),
        "ADSR":   page([("ATTACK", "5", .05), ("DECAY", "300", .3), ("SUSTAIN", "60", .6), ("RELEASE", "500", .5)],
                       [("A.CURVE", "0", .5), ("D.CURVE", "0", .5), ("R.CURVE", "0", .5), ("SPREAD", "0", 0)]),
    },
    "defaults": ["RANDOM", "RANDOM", "WAVE", "WAVE"],
    "extraSource": "pad pressure (Perform macros, action pads, per-voice aftertouch in Keys)",
}

# ------------------------------------------------------------ label map
# Every printed MPC Sample label, and what it does in MAGPIE.
LABELS = [
    {"label": "SAMPLE", "shift": "INPUT CONFIG", "magpie": "SOUND, the home screen: the pads play the track, the knobs shape its engine", "shiftMagpie": "which inputs it hears, how loud, and monitoring", "s4": "[TRACK]"},
    {"label": "SEQ", "shift": "STEP EDIT", "magpie": "STEPS: this track's pattern, a step to a pad. Again: SCENES, the sections of a song", "shiftMagpie": "STEP EDIT, one step in detail", "s4": "[SCENE]"},
    {"label": "PAD FX", "shift": "FLEX BEAT", "magpie": "PERFORM: 12 macros set by pressure, and the engine's actions", "shiftMagpie": "FLEX BEAT: repeats, reverse, half speed, tape stop and gate", "s4": "[PERFORM]"},
    {"label": "KNOB FX", "shift": "FX SELECT", "magpie": "EFFECTS: the track's chain, and the modulators. Hold it and a pad picks a slot", "shiftMagpie": "choose what goes in the selected slot", "s4": "device buttons and [MOD]"},
    {"label": "MUTE", "shift": "UNMUTE ALL", "magpie": "MIX: mute, solo, level, pan, filter and sends", "shiftMagpie": "unmute every track", "s4": "[MIX]"},
    {"label": "16 LEVELS", "shift": "TYPE", "magpie": "the pads play a scale; on LOOPER and STREAM, the loop at 16 pitches", "shiftMagpie": "scale, velocity or tune", "s4": "(MIDI keyboard)"},
    {"label": "CHOP", "shift": "NOTE ON", "magpie": "slices of the sample on the pads (SAMPLER, STRETCH)", "shiftMagpie": "slices held, or played out", "s4": "(none)"},
    {"label": "LOOP", "shift": "REVERSE", "magpie": "loops the sample on SAMPLER and STRETCH; on anything else, presses what was just played onto the track's tape", "shiftMagpie": "reverse", "s4": "REVERSE action"},
    {"label": "SHIFT", "shift": None, "magpie": "hold it for what's printed under each control, and K1-K3's second three", "shiftMagpie": None, "s4": "[CTRL]"},
    {"label": "ERASE", "shift": "COPY", "magpie": "hold it and tap a pad or turn a knob to clear or reset", "shiftMagpie": "copy, then paste on the target", "s4": "[CLEAR] and [COPY]"},
    {"label": "SAMPLE SELECT", "shift": "SAVE SAMPLE", "magpie": "BROWSE the card's samples", "shiftMagpie": "save this track's sample to the card", "s4": "LOAD action"},
    {"label": "NOTE REPEAT", "shift": "TRIPLET", "magpie": "the track's arp: plain note repeat until you ask for more", "shiftMagpie": "swap straight and triplet", "s4": "(none)"},
    {"label": "TAP TEMPO", "shift": "METRO", "magpie": "tap the tempo; hold it and turn the ENCODER to set it", "shiftMagpie": "METRONOME, count-in and recording length", "s4": "SELECT encoder (tempo)"},
    {"label": "PAD BANK", "shift": "PREVIOUS BANK", "magpie": "the track, A to D; in SCENES, the bank. Hold it and turn, or tap a pad, to pick one", "shiftMagpie": "the one before", "s4": "(track buttons)"},
    {"label": "B1 B2 B3", "shift": None, "magpie": "this screen's buttons; their jobs print right above them", "shiftMagpie": None, "s4": "tapping a device again (pages)"},
    {"label": "K1 K2 K3", "shift": None, "magpie": "the top three settings on the page", "shiftMagpie": "the bottom three", "s4": "parameter encoders"},
    {"label": "ENCODER", "shift": None, "magpie": "the cursor: turn to move through what's on the screen, push to do it", "shiftMagpie": "push for the MENU", "s4": "SELECT encoder"},
    {"label": "- / +", "shift": "UNDO / REDO", "magpie": "one back or one on, like the ENCODER", "shiftMagpie": "undo and redo", "s4": "UP / DOWN actions"},
    {"label": "FADER", "shift": None, "magpie": "one job everywhere, picked with SHIFT + pad 9: track level, scene morph, macro, APX or main level", "shiftMagpie": None, "s4": "(none)"},
    {"label": "SAMPLE RECORD", "shift": "RECALL", "magpie": "RECORD into a track, from the input, another track or the main output", "shiftMagpie": "the last 25 seconds of input, whether or not you'd pressed record", "s4": "RECORD action"},
    {"label": "SEQ RECORD", "shift": "RECALL", "magpie": "record the sequencer: pads write notes and pressure, knobs write locks", "shiftMagpie": "record the main output to a file", "s4": "[CTRL] + [PLAY/STOP]"},
    {"label": "PLAY", "shift": "CONTINUE", "magpie": "play from the top", "shiftMagpie": "play from where it stopped", "s4": "[PLAY/STOP]"},
    {"label": "STOP", "shift": None, "magpie": "stop; again to silence everything", "shiftMagpie": "held for a second: back to Akai's OS", "s4": "[PLAY/STOP]"},
]

# Shift + pad functions, using the label printed under each pad.
PAD_SHIFT = [
    (1, "FULL LEVEL", "every pad plays at full strength"),
    (2, "HALF SEQ", "halve the track's pattern"),
    (3, "DOUBLE SEQ", "double the track's pattern"),
    (4, "COUNT-IN", "a bar of clicks before recording the sequencer"),
    (5, "COMPRESSOR", "the main compressor, a step at a time"),
    (6, "HALF SPEED", "a STREAM or LOOPER at half speed"),
    (7, "DOUBLE SPEED", "a STREAM or LOOPER at double speed"),
    (8, "MIDI CONFIG", "ports, channels, notes out, sync, MIDI LEARN, screen reader, knob takeover"),
    (9, "FADER", "the fader's one job: track level, scene morph, macro, APX or main level"),
    (10, "REC QUANTIZE", "recorded notes onto the steps, or where you played them"),
    (11, "RESAMPLE", "RECORD, from the main output"),
    (12, "SONG", "put scenes in order"),
    (13, "TRIM SAMPLE", "START and LENGTH, on SOUND"),
    (14, "TIME CORRECT", "every note of the track back onto its step"),
    (15, "WARP", "STREAM or STRETCH follows the tempo"),
    (16, "PROJECT", "save, load, and where SD CARD ACCESS is"),
]

# ----------------------------------------------------------------- views


def grid(rows):
    """rows are listed top (pads 13-16) to bottom (pads 1-4)."""
    out = []
    for r, row in enumerate(rows):
        for c, p in enumerate(row):
            d = {"pad": (3 - r) * 4 + c + 1}
            d.update(p)
            out.append(d)
    return sorted(out, key=lambda x: x["pad"])


def tracks_row(tap="focus track"):
    return [{"role": "track", "track": t["id"], "tap": tap} for t in TRACKS]


VIEWS = [  # what each does is described in docs/04-navigation.md and docs/05-pads.md
    {"id": "sound", "name": "SOUND", "button": "SAMPLE", "s4": "[TRACK]"},
    {"id": "effects", "name": "EFFECTS", "button": "KNOB FX", "s4": "device buttons and [MOD]"},
    {"id": "perform", "name": "PERFORM", "button": "PAD FX", "s4": "[PERFORM]"},
    {"id": "scenes", "name": "SCENES", "button": "SEQ, SEQ", "s4": "[SCENE]"},
    {"id": "steps", "name": "STEPS", "button": "SEQ", "s4": "(none)"},
    {"id": "mix", "name": "MIX", "button": "MUTE", "s4": "[MIX]"},
    {"id": "record", "name": "RECORD", "button": "SAMPLE RECORD", "s4": "RECORD action"},
    {"id": "browse", "name": "BROWSE", "button": "SAMPLE SELECT", "s4": "LOAD action"},
    {"id": "project", "name": "PROJECT", "button": "SHIFT + pad 16", "s4": "project menu"},
]

DOC = {
    "$comment": "MAGPIE machine-readable map. Generated by tools/build_map.py; edit there. Pad 1 is bottom-left, pad 16 top-right.",
    "version": "0.6.0",
    "screen": SCREEN,
    "controls": {
        "parameterPage": "8 parameters in 2 rows of 4. K1, K2, K3 and the ENCODER edit the active row; -/+ switch rows.",
        "devicePages": "B1 flips page 1 / 2 (tapping the device pad again does too, as on the S-4). B2 MOVE: -/+ move the focused effect earlier or later in the lane. B3 opens the device list for that lane position.",
        "takeover": {"default": "scaled", "options": ["pickup", "scaled", "instant"]},
        "fineAdjust": "SHIFT + turn",
        "parameterModes": "push the ENCODER, then turn a knob to change that parameter's mode",
        "shiftPad": "SHIFT + pad always does what is printed under the pad, in every view",
        "help": {
            "enter": "tap SHIFT alone (press and release without touching anything else); tap it again to leave",
            "screen": "a line drawing of the panel for the current view: controls with a job here are outlined, the rest are faint; the last control pressed is filled, and its name and job show underneath",
            "behaviour": "while HELP is on, any control explains itself instead of acting: buttons, pads, K1-K3, the ENCODER, -/+ and the fader. View buttons explain the view they open",
            "why": "no timing and no chord: SHIFT alone does nothing otherwise, and holding SHIFT with another control still does the printed job",
        },
        "fader": {
            "perView": "each view's fader job is in views[].fader",
            "pin": "SHIFT + PAD 9 (FADER) pins the fader to one target in every view; the status bar shows FDR PIN",
            "takeover": "the fader stays where it is when the view changes, so its new target uses the same Catch as the knobs: nothing changes until it reaches the value",
        },
    },
    "labels": LABELS,
    "padShift": [{"pad": n, "label": l, "magpie": c} for n, l, c in PAD_SHIFT],
    "tracks": TRACKS,
    "slots": SLOTS,
    "devices": DEVICES,
    "effects": EFFECTS,
    "lane": LANE,
    "modulators": MODULATORS,
    "apx": APX,
    "views": VIEWS,
    "voices": {"total": 32, "perTrackDefault": 8, "pool": "shared, with per-track caps"},
    # Lanes list devices in order. Track 1 starts with a sound and a beat (engine.cpp);
    # tracks 2-4 start EMPTY, waiting for a sound. Every core effect starts bypassed,
    # so switching one on shows what it does.
    "defaultProject": {
        "tracks": [
            {"track": "t1", "lane": ["strike", "grains", "resonator", "drive", "echo"], "bypass": ["grains", "resonator", "drive", "echo"]},
            {"track": "t2", "lane": ["empty", "grains", "resonator", "drive", "echo"], "bypass": ["grains", "resonator", "drive", "echo"]},
            {"track": "t3", "lane": ["empty", "grains", "resonator", "drive", "echo"], "bypass": ["grains", "resonator", "drive", "echo"]},
            {"track": "t4", "lane": ["empty", "grains", "resonator", "drive", "echo"], "bypass": ["grains", "resonator", "drive", "echo"]},
        ]
    },
}

DEVICES_MD = ROOT / "docs" / "07-devices.md"
SLOT_NAMES = {"source": "Source", "grains": "Grains", "resonator": "Resonator", "drive": "Drive", "echo": "Echo"}


def _page_rows(d):
    """The device's settings as the screen shows them: six a page, ENVELOPE's on a page of their own."""
    from gen_params import ENVELOPE, ENV_SIXTH, EQ
    cells = [c for pg in d["pages"] for row in pg for c in row if c]
    env = ENVELOPE + [x for x in [ENV_SIXTH.get(d["id"])] if x] if any(c[0] == "ENVELOPE" for c in cells) else []
    by = {c[0]: c for c in cells}
    first = d.get("order", [])
    cells = [by[x] for x in first] + [c for c in cells if c[0] not in first]
    groups = []
    eq = EQ if any(c[0] == "EQ LOW" for c in cells) else []
    main = [c for c in cells if c[0] not in env and c[0] not in eq]
    groups += [(str(n // 6 + 1), main[n:n + 6]) for n in range(0, len(main), 6)]
    if eq:
        groups.append(("EQ", [by[x] for x in eq]))
    if env:
        groups.append(("ENVELOPE", [by[x] for x in env]))
    out = ["| Page | K1 | K2 | K3 | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |", "| --- | --- | --- | --- | --- | --- | --- |"]
    for name, six in groups:
        six = six + [None] * (6 - len(six))
        out.append(f"| {name} | " + " | ".join(f"{c[0]} `{c[1]}`" if c else "" for c in six) + " |")
    return out


def devices_chapter():
    """docs/07-devices.md, generated so the tables always match the JSON."""
    out = ["# 07 · Devices", "",
           "> Generated by `tools/build_map.py` from [`data/magpie-map.json`](data/magpie-map.json). Edit the generator, not this file.", "",
           "Settings are shown six at a time, as on the screen: **K1–K3** turn the top three and **SHIFT + K1–K3** the bottom three. "
           "**B1/B2** or the **ENCODER** turn pages. Values are what a new one starts at. Engines that play notes have "
           "[LEAN, 2ND and TOUCH](04-navigation.md#sound--sample) after these.", "",
           "Each track's lane starts as SOURCE → GRAINS → RESONATOR → DRIVE → ECHO. The core effects can be moved and bypassed, and up to two "
           "[insert effects](#effects-library) can go anywhere after the source. The instruments (STRIKE, LATTICE, WAVETABLE, SWARM) "
           "are covered in depth in [Instruments](08-instruments.md).", ""]
    cur = None
    for d in DEVICES:
        if d["slot"] != cur:
            cur = d["slot"]
            out += [f"## {SLOT_NAMES[cur]}", ""]
        out += [f"### {d['name']}", "", d["what"], ""]
        out += _page_rows(d)
        acts = " · ".join(f"{g} {a}" for g, a in zip(ACTION_GLYPHS, d["actions"]))
        out += ["", f"**Action pads:** {acts}", ""]
    out += ["## Effects library", "",
            "Up to two of these per track, anywhere after the source. Effects written as `.efx` files join the same list ([how](13-modules.md)).", "",
            "| Effect | Group | What it does |", "| --- | --- | --- |"]
    for e in EFFECTS:
        out.append(f"| [{e['name']}](#{e['name'].lower().replace(' ', '-')}) | {e['group']} | {e['what']} |")
    out.append("")
    group = None
    for e in EFFECTS:
        if e["group"] != group:
            group = e["group"]
            out += [f"### {group}", ""]
        out += [f"#### {e['name']}", "", e["what"], ""]
        out += _page_rows(e)
        out.append("")
    return "\n".join(out)


if __name__ == "__main__":
    for d in DEVICES:
        for p in d["pages"]:
            for row in p:
                assert len(row) == 4, d["id"]
                for prm in row:
                    if prm:
                        assert len(prm[0]) <= 8, ("label > 8 chars", d["id"], prm[0])
                        assert len(prm[1]) <= 6, ("value > 6 chars", d["id"], prm[1])
        for m in d.get("voices", []):
            for x in m["models"]:
                assert len(x) <= 6, ("model > 6 chars", x)
        for x in d.get("tuningShort", []):
            assert len(x) <= 6, ("tuning short > 6 chars", x)
        if isinstance(d.get("tunings"), list):
            assert len(d["tunings"]) == len(d["tuningShort"])
    ids = {d["id"] for d in DEVICES} | {e["id"] for e in EFFECTS}
    for e in EFFECTS:
        assert len(e["name"]) <= 9, ("effect name > 9", e["name"])
        for row in e["pages"][0]:
            assert len(row) == 4, e["id"]
            for prm in row:
                if prm:
                    assert len(prm[0]) <= 8, ("label > 8 chars", e["id"], prm[0])
                    assert len(prm[1]) <= 6, ("value > 6 chars", e["id"], prm[1])
    for d in DEVICES:
        for key in ("tables", "animations"):
            for x in d.get(key, []):
                assert len(x) <= 6, (key, x)
    for t in DOC["defaultProject"]["tracks"]:
        lane = t["lane"]
        assert len(lane) <= LANE["maxSlots"], t
        assert [x for x in lane if x in CORE_EFFECTS] and sorted(x for x in lane if x in CORE_EFFECTS) == sorted(CORE_EFFECTS), t
        assert sum(1 for x in lane if x not in CORE_EFFECTS and x != lane[0]) <= LANE["maxInserts"], t
        assert all(x in ids for x in lane), t
    for t in MODULATORS["types"].values():
        for row in t:
            for prm in row:
                if prm:
                    assert len(prm[0]) <= 8 and len(prm[1]) <= 6, prm
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps(DOC, ensure_ascii=False, indent=2) + "\n")
    print(f"wrote {OUT.relative_to(ROOT)} ({OUT.stat().st_size} bytes)")
    DEVICES_MD.write_text(devices_chapter())
    print(f"wrote {DEVICES_MD.relative_to(ROOT)}")
