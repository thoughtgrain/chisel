#!/usr/bin/env python3
"""Build docs/data/chisel-map.json, the single source of truth for CHISEL.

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
OUT = ROOT / "docs" / "data" / "chisel-map.json"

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
# inspired CHISEL, under CHISEL's own plain names. STRIKE and LATTICE are
# CHISEL's instruments and fit the same 2 pages x 8 parameter shape.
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
    {"id": "strike", "slot": "source", "name": "STRIKE", "kind": "instrument",
     "what": "An 8-voice drum synth. Page 1 edits the selected voice, including its own APX amount; page 2 is the whole kit, where APX ALL offsets every voice at once. Program it from the pads in Keys or Step edit.",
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
     "what": "A flexible 8-voice synth with four models (FM, SOFT, KEYS, PLUCK) built on microtonal tuning tables. Page 1 is the sound, with APX on the ENCODER; page 2 is the tuning.",
     "visual": "tuning",
     "pages": [page([("MODEL", "FM", 0), ("TIMBRE", "2.00", .3), ("COLOR", "45", .45), ("MORPH", "20", .2)],
                    [("ATTACK", "3", .03), ("DECAY", "600", .5), ("RELEASE", "900", .55), ("APX", "30", .3)]),
               page([("TUNING", "19-EDO", .3), ("ROOT", "C", 0), ("DRIFT", "12", .12), ("DETUNE", "6", .06)],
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
     "what": "An 8-voice synth with two wavetable oscillators. Each oscillator's position moves under one of 12 animations, and BLEND crossfades them. Page 1 is the motion, with APX on the ENCODER; page 2 is tuning and envelope, using LATTICE's tuning tables.",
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
     "what": "A thick synth built from a cluster of detuned wavetable oscillators around one main oscillator. SWARM sets how many, DETUNE how far apart, NOISE adds breath, and the animated position keeps the stack moving. APX sits on the ENCODER of page 1.",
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
     "what": "Granular processing with up to 64 grains over a 4-second buffer.",
     "visual": "buffer",
     "pages": [page([("PITCH", "+0", .5), ("RATE", "1/16", .5), ("SIZE", "42", .42), ("CONTOUR", "50", .5)],
                    [("SCAN", "STRTCH", .3), ("SPRAY", "20", .2), ("PATTERN", "0", 0), ("WET", "60", .6)]),
               page([("R.PITCH", "0", 0), ("R.RATE", "15", .15), ("R.SIZE", "10", .1), ("R.AMP", "20", .2)],
                    [("R.REV", "0", 0), ("FEEDBACK", "0", 0)])],
     "actions": ["LOCK", "—", "—", "—"]},
    # ---------------- RESONATOR
    {"id": "resonator", "slot": "resonator", "name": "RESONATOR", "kind": "core",
     "what": "A 48-band resonant filterbank.",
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
COSTS = {"empty": 0, "stream": 3, "looper": 2, "sampler": 4, "stretch": 4, "strike": 4, "lattice": 5, "wavetable": 5, "swarm": 7,
         "grains": 7, "resonator": 5, "drive": 2, "echo": 3}
for d in DEVICES:
    d["cost"] = COSTS[d["id"]]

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

# APX: one parameter that walks a sound from clean to broken. Each stage
# fades in over its quarter of the range and stays in above it, so the
# stages stack. On LATTICE, WAVETABLE and SWARM it's per patch; on STRIKE
# it's per voice, with APX ALL on the kit page offsetting every voice.
APX = {
    "range": [0, 100],
    "stages": [
        {"from": 0,  "to": 25,  "name": "TUNING", "lattice": "notes drift off the tuning table and the period stretches", "strike": "each hit lands slightly off pitch, more on toms and metals"},
        {"from": 25, "to": 50,  "name": "NOISE",  "lattice": "breath and bit noise mixed into the voice", "strike": "a noise layer and bit noise under every hit"},
        {"from": 50, "to": 75,  "name": "JITTER", "lattice": "timing, pitch and envelope jitter per note", "strike": "micro-timing and decay jitter per hit"},
        {"from": 75, "to": 100, "name": "GLITCH", "lattice": "stutters, sample-rate drops and reversed fragments", "strike": "ratchet bursts, reversed tails and sample-rate drops"},
    ],
    "seed": "parameter mode: push the ENCODER and turn to switch APX between FREE (new randomness every note) and HOLD (one seed, so a glitch repeats)",
    "aftertouch": "default aftertouch target on LATTICE and STRIKE",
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
# Every printed MPC Sample label, and what it does in CHISEL.
# "fit" says how well the printed word already describes the CHISEL job.
LABELS = [
    # mode buttons
    {"label": "SAMPLE", "shift": "INPUT CONFIG", "chisel": "TRACK view: device pages", "shiftChisel": "per-track audio input (stereo, in 1, in 2, sends only)", "s4": "[TRACK] + device buttons", "fit": "good"},
    {"label": "SEQ", "shift": "STEP EDIT", "chisel": "SCENE view: 16 scenes per pad bank, 128 total", "shiftChisel": "STEP edit for STRIKE and the synth tracks", "s4": "[SCENE]", "fit": "good"},
    {"label": "PAD FX", "shift": "FLEX BEAT", "chisel": "PERFORM view: pressure macros; B1 latches, as in Akai's own Pad FX", "shiftChisel": "select a macro to map", "s4": "[PERFORM]", "fit": "exact"},
    {"label": "KNOB FX", "shift": "FX SELECT", "chisel": "MOD view: tap for modulators, hold + turn a knob to map", "shiftChisel": "choose the modulator type", "s4": "[MOD]", "fit": "exact"},
    # pad play buttons
    {"label": "MUTE", "shift": "UNMUTE ALL", "chisel": "MIX view: levels, filters, launch and mute per track", "shiftChisel": "unmute all tracks", "s4": "[MIX]", "fit": "good"},
    {"label": "16 LEVELS", "shift": "TYPE", "chisel": "KEYS view: play the focused track's source from the pads", "shiftChisel": "pick the scale or tuning table", "s4": "(MIDI keyboard)", "fit": "good"},
    {"label": "CHOP", "shift": "NOTE ON", "chisel": "slice a STREAM or LOOPER sample to 16 pads for Keys", "shiftChisel": "trigger on note-on only", "s4": "(none)", "fit": "exact"},
    {"label": "LOOP", "shift": "REVERSE", "chisel": "loop on/off for the focused source", "shiftChisel": "reverse the focused source", "s4": "REVERSE action", "fit": "exact"},
    # editing
    {"label": "SHIFT", "shift": None, "chisel": "hold for secondary functions; tap alone to toggle HELP", "shiftChisel": None, "s4": "[CTRL]", "fit": "exact"},
    {"label": "ERASE", "shift": "COPY", "chisel": "hold + target to clear: a parameter, insert, track or scene", "shiftChisel": "copy the focused device or track; press again on the target to paste", "s4": "[CLEAR] and [COPY]", "fit": "exact"},
    {"label": "SAMPLE SELECT", "shift": "SAVE SAMPLE", "chisel": "sample browser, loads into the focused source", "shiftChisel": "save the focused buffer", "s4": "LOAD action", "fit": "exact"},
    {"label": "NOTE REPEAT", "shift": "TRIPLET", "chisel": "the focused track's ARP, from plain note repeat to generative patterns", "shiftChisel": "swap the arp between straight and triplet", "s4": "(none)", "fit": "exact"},
    {"label": "TAP TEMPO", "shift": "METRO", "chisel": "tap tempo; hold + ENCODER sets BPM", "shiftChisel": "metronome", "s4": "SELECT encoder (tempo)", "fit": "exact"},
    {"label": "PAD BANK", "shift": "PREVIOUS BANK", "chisel": "SCENE: banks A-H (8 x 16 = 128 scenes); KEYS: octave or tuning period", "shiftChisel": "previous bank", "s4": "(scene list)", "fit": "good"},
    # navigation
    {"label": "B1 B2 B3", "shift": None, "chisel": "page and function buttons; their job is printed on screen right above them", "shiftChisel": None, "s4": "tapping a device again (pages), [CTRL] + device (device list)", "fit": "exact"},
    {"label": "K1 K2 K3", "shift": None, "chisel": "columns 1-3 of the active parameter row", "shiftChisel": "fine adjust", "s4": "parameter encoders", "fit": "exact"},
    {"label": "ENCODER", "shift": None, "chisel": "column 4 of the active row; scrolls lists; push to pick a parameter mode", "shiftChisel": "fine adjust", "s4": "SELECT encoder + 4th parameter encoder", "fit": "good"},
    {"label": "- / +", "shift": "UNDO / REDO", "chisel": "move the active parameter row up or down; previous / next in lists and scenes", "shiftChisel": "undo / redo", "s4": "UP / DOWN actions", "fit": "exact"},
    {"label": "FADER", "shift": None, "chisel": "a job per view (track level, scene morph, macro, mod depth, main level, APX, step velocity); SHIFT + PAD 9 pins it to one target", "shiftChisel": None, "s4": "(none)", "fit": "exact"},
    # transport and recording
    {"label": "SAMPLE RECORD", "shift": "RECALL", "chisel": "record into the focused LOOPER or STREAM", "shiftChisel": "grab the last 25 s of input into LOOPER", "s4": "RECORD action", "fit": "exact"},
    {"label": "SEQ RECORD", "shift": "RECALL", "chisel": "record the sequencer: pads write notes, knob moves write locks, while playing", "shiftChisel": "record the main output to a file", "s4": "[CTRL] + [PLAY/STOP]", "fit": "good"},
    {"label": "PLAY", "shift": "CONTINUE", "chisel": "start all four tracks in sync", "shiftChisel": "continue", "s4": "[PLAY/STOP]", "fit": "exact"},
    {"label": "STOP", "shift": None, "chisel": "stop; press twice to stop all audio", "shiftChisel": None, "s4": "[PLAY/STOP]", "fit": "exact"},
]

# Shift + pad functions, using the label printed under each pad.
PAD_SHIFT = [
    (1, "FULL LEVEL", "fixed velocity in KEYS and STEP"),
    (2, "HALF SEQ", "halve the STEP pattern length"),
    (3, "DOUBLE SEQ", "double the STEP pattern length"),
    (4, "COUNT-IN", "count-in before SAMPLE RECORD"),
    (5, "COMPRESSOR", "main bus compressor (MIX page 2)"),
    (6, "HALF SPEED", "focused LOOPER or STREAM at half speed"),
    (7, "DOUBLE SPEED", "focused LOOPER or STREAM at double speed"),
    (8, "MIDI CONFIG", "MIDI channel per track, program-change scene launch"),
    (9, "FADER", "pin the fader to one target in every view (track level, device WET, main level or a macro); again to unpin"),
    (10, "REC QUANTIZE", "scene launch quantize"),
    (11, "RESAMPLE", "what the focused LOOPER or STREAM records from: the input, another track (before its fader) or the main mix"),
    (12, "SONG", "scene chain list"),
    (13, "TRIM SAMPLE", "STREAM start and length"),
    (14, "TIME CORRECT", "STREAM tempo mode: stretch"),
    (15, "WARP", "GRAINS spray mode: warp"),
    (16, "PROJECT", "project view: new, save, load, and CONFIG"),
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


VIEWS = [
    {"id": "track", "name": "TRACK", "fader": 'level of the focused track', "button": "SAMPLE", "s4": "TRACK + device buttons", "home": True,
     "bButtons": ["PAGE", "MOVE", "DEVICES"],
     "knobs": "active row of the focused device page",
     "lane": "pads 9-12 then 5-7 show the lane in order; an empty position reads + ADD",
     "pads": grid([
         tracks_row(),
         [{"role": "lane", "position": i, "tap": "open; tap again for page 2; + ADD opens the effects list", "erase": "remove an insert, or bypass a core effect"} for i in (1, 2, 3, 4)],
         [{"role": "lane", "position": i, "tap": "open; tap again for page 2; + ADD opens the effects list", "erase": "remove an insert, or bypass a core effect"} for i in (5, 6, 7)]
         + [{"role": "utility", "name": "TEMP", "tap": "toggle: start temporary changes, tap again to revert"}],
         [{"role": "action", "index": g, "pressure": True, "source": "focused device"} for g in ACTION_GLYPHS],
     ])},
    {"id": "scene", "name": "SCENE", "fader": 'morph: bottom is the playing scene, top is the cued scene; parameter values crossfade between them, and at the top the cued scene takes over', "button": "SEQ", "s4": "SCENE",
     "bButtons": ["CHAIN", "LOCK", "RANDOM"],
     "knobs": [["QUANTIZE", "CHANCE", "RULE", "SCENE"]],
     "pads": grid([[{"role": "scene", "index": i, "tap": "launch at quantize; tap the playing scene to retrigger", "erase": "clear", "withB1": "add to chain", "withB2": "lock"} for i in r]
                   for r in [[13, 14, 15, 16], [9, 10, 11, 12], [5, 6, 7, 8], [1, 2, 3, 4]]]),
     "padBank": "A-H selects scenes 1-16, 17-32 ... 113-128"},
    {"id": "perform", "name": "PERFORM", "fader": "the selected macro's amount", "button": "PAD FX", "s4": "PERFORM",
     "bButtons": ["LATCH", "MAP", "UNMAP"],
     "knobs": "macros 1-4 (row 1) or 5-8 (row 2); -/+ switches",
     "pads": grid([
         [{"role": "perform-mod", "index": g} for g in ACTION_GLYPHS],
         [{"role": "macro", "index": i, "pressure": True} for i in (5, 6, 7, 8)],
         [{"role": "macro", "index": i, "pressure": True} for i in (1, 2, 3, 4)],
         [{"role": "action-macro", "index": g, "pressure": True} for g in ACTION_GLYPHS],
     ])},
    {"id": "mod", "name": "MOD", "fader": "depth of the selected modulator; with a SEQ modulator's steps open, the selected step's value", "button": "KNOB FX", "s4": "MOD",
     "bButtons": ["MAP", "BIPOLAR", "TYPE"],
     "knobs": "active row of the selected modulator",
     "mapping": "hold KNOB FX (or B1 to latch), tap a modulator pad, open any device page and turn a knob; the direction sets the sign",
     "pads": grid([
         [{"role": "mod-group", "group": g} for g in MODULATORS["groups"]],
         [{"role": "mod-type", "type": t, "tap": "set type of selected modulator"} for t in MODULATORS["types"]],
         tracks_row("pick the track whose modulators you edit"),
         [{"role": "modulator", "index": g} for g in ACTION_GLYPHS],
     ])},
    {"id": "mix", "name": "MIX", "fader": 'main output level', "button": "MUTE", "s4": "MIX", "columnsAreTracks": True,
     "bButtons": ["PAGE 1", "PAGE 2", "ROUTE"],
     "route": "B3 opens the focused track's sends to the other tracks, the S-4's track routing",
     "knobs": [["LEVEL 1", "LEVEL 2", "LEVEL 3", "LEVEL 4"], ["FILTER 1", "FILTER 2", "FILTER 3", "FILTER 4"],
               ["PAN 1", "PAN 2", "PAN 3", "PAN 4"], ["COMPRESS", "MAIN", "—", "—"]],
     "pads": grid([
         [{"role": "select", "track": t["id"]} for t in TRACKS],
         [{"role": "launch", "track": t["id"], "tap": "play / stop (tails ring out)"} for t in TRACKS],
         [{"role": "mute", "track": t["id"]} for t in TRACKS],
         [{"role": "monitor", "track": t["id"]} for t in TRACKS],
     ])},
    {"id": "keys", "name": "KEYS", "fader": "APX on the focused track's source, for playing the glitch by hand", "button": "16 LEVELS", "s4": "(external MIDI keyboard)",
     "bButtons": ["OCT -", "OCT +", "TYPE"],
     "bySource": {
         "lattice": "16 consecutive degrees of the active tuning table from ROOT; PAD BANK moves by one period",
         "wavetable": "same as LATTICE: degrees of the active tuning table",
         "swarm": "same as LATTICE: degrees of the active tuning table",
         "sampler": "16 scale degrees; SHIFT + 16 LEVELS picks the scale",
         "strike": "pads 1-8 play voices 1-8, pads 9-16 play them accented",
         "stream": "16 slices (CHOP)",
         "looper": "16 slices (CHOP)",
         "stretch": "16 slices (CHOP), each stretched to the tempo",
     }},
    {"id": "step", "name": "STEP", "fader": 'velocity of the selected step', "button": "SHIFT + SEQ (STEP EDIT)", "s4": "(none, CHISEL addition)",
     "bButtons": ["VOICE", "ACCENT", "LENGTH"],
     "bySource": {"strike": "16 steps for the selected voice", "lattice": "16 note triggers; K1 sets the step's degree",
                  "wavetable": "as LATTICE", "swarm": "as LATTICE"}},
]

DOC = {
    "$comment": "CHISEL machine-readable map. Generated by tools/build_map.py; edit there. Pad 1 is bottom-left, pad 16 top-right.",
    "version": "0.4.0",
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
    "padShift": [{"pad": n, "label": l, "chisel": c} for n, l, c in PAD_SHIFT],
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


def _page_rows(pages):
    rows = []
    for pi, pg in enumerate(pages):
        for ri, row in enumerate(pg):
            if all(p is None for p in row):
                continue
            cells = [f"{p[0]} `{p[1]}`" if p else "—" for p in row]
            rows.append(f"| {pi + 1} | {ri + 1} | " + " | ".join(cells) + " |")
    return rows


def devices_chapter():
    """docs/07-devices.md, generated so the tables always match the JSON."""
    out = ["# 07 · Devices", "",
           "> Generated by `tools/build_map.py` from [`data/chisel-map.json`](data/chisel-map.json). Edit the generator, not this file.", "",
           "Every device has up to 2 pages of 8 parameters, laid out in 2 rows of 4. **K1, K2, K3** and the **ENCODER** edit the active row; "
           "**−/+** switch rows; **B1** (or tapping the device pad again) flips the page; **B3** opens the device list for that lane position. "
           "Values shown are the defaults the walkthrough site uses.", "",
           "**Cost** is each device's estimated share of the DSP budget, in percent. These numbers are placeholders until I can profile on hardware; "
           "what matters is the ratio between devices. A bypassed device costs nothing.", "",
           "Each track's lane starts as SOURCE → GRAINS → RESONATOR → DRIVE → ECHO. The core effects can be moved and bypassed, and up to two "
           "[insert effects](#effects-library) can go anywhere after the source. The instruments (STRIKE, LATTICE, WAVETABLE, SWARM) "
           "are covered in depth in [Instruments](08-instruments.md).", ""]
    cur = None
    for d in DEVICES:
        if d["slot"] != cur:
            cur = d["slot"]
            out += [f"## {SLOT_NAMES[cur]}", ""]
        out += [f"### {d['name']}", "", d["what"], "", f"**Cost:** {d['cost']}%", "",
                "| Page | Row | K1 | K2 | K3 | ENCODER |", "| --- | --- | --- | --- | --- | --- |"]
        out += _page_rows(d["pages"])
        acts = " · ".join(f"{g} {a}" for g, a in zip(ACTION_GLYPHS, d["actions"]))
        out += ["", f"**Action pads:** {acts}", ""]
    out += ["## Effects library", "",
            "Up to two of these per track, anywhere after the source. Each has one page of 8 parameters.", "",
            "| Effect | Group | Cost | What it does |", "| --- | --- | --- | --- |"]
    for e in EFFECTS:
        out.append(f"| [{e['name']}](#{e['name'].lower().replace(' ', '-')}) | {e['group']} | {e['cost']}% | {e['what']} |")
    out.append("")
    group = None
    for e in EFFECTS:
        if e["group"] != group:
            group = e["group"]
            out += [f"### {group}", ""]
        out += [f"#### {e['name']}", "", e["what"], "",
                "| Row | K1 | K2 | K3 | ENCODER |", "| --- | --- | --- | --- | --- |"]
        for ri, row in enumerate(e["pages"][0]):
            if all(p is None for p in row):
                continue
            out.append(f"| {ri + 1} | " + " | ".join(f"{p[0]} `{p[1]}`" if p else "—" for p in row) + " |")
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
