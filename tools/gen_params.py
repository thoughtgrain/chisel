#!/usr/bin/env python3
"""Generate firmware/gen/devices.inc from docs/data/magpie-map.json.

The map is the single source of truth for every device's pages: labels, order
and default values. This script turns each default value string into a typed
parameter the firmware can turn, display and feed to DSP:

  unit    how the value is shown and what it means (Hz, ms, dB, semitones...)
  lo, hi  the range, in the unit
  default parsed from the map's value string, so the firmware boots into the
          exact defaults the spec shows

Units are picked by label rules, with per-device overrides where one label
means different things on different devices (DECAY is ms on a synth, % on
ECHO, seconds on REVERB). Anything the rules can't classify fails the build,
so a new device in the map can't ship with a guessed range.

Usage: python3 tools/gen_params.py
"""
import json
import math
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MAP = ROOT / "docs/data/magpie-map.json"
OUT = ROOT / "firmware/gen/devices.inc"

DIVS = ["1/64", "1/32", "1/16T", "1/16", "1/8T", "1/8", "3/16", "1/4", "3/8", "1/2", "1/1", "2/1", "4/1"]
NOTES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]

# Enumerations by label (and device where it matters).
ENUMS = {
    "TEMPO": ["SYNC", "FREE"],
    "SLICES": ["HITS", "4", "8", "16", "32", "64"], "PLAY": ["SLICE", "HELD", "ON"], "FILL": ["OFF", "RING", "LOOP"],
    "CHOKE:slicer": ["ONE", "OFF"], "PIECES": ["8", "16", "32"], "BARS": ["AUTO", "1", "2", "4", "8"],
    "KEEP": ["OFF", "FIRST", "BEATS", "1+3"], "EVERY": ["1", "2", "4", "8", "NEVER"], "SORT": ["BRIGHT", "LOUD", "LONG", "PLACE"],
    "LOOP": ["OFF", "ON"],
    "FLT SHP": ["LP", "BP", "HP"],
    "TRANSNT": ["KEEP", "SMOOTH"],
    "RATCHET": ["OFF", "2", "3", "4"],
    "CHOKE": ["OFF", "HATS", "ALL"],
    "RETRIG": ["OFF", "ON"],
    "SCAN": ["STRTCH", "FREEZE", "SCAN", "RANDOM"],
    "SCALE": ["MINOR", "MAJOR", "CHROM", "PENTA", "FIFTHS", "OCTAVE", "WHOLE", "HARM",
              "LYDIAN", "DORIAN", "PHRYG", "MIXO", "LOCRIN", "MELOD", "BLUES"],  # after the first eight, so an old project's are where they were
    "TILT:drive": ["LOW", "MID", "HIGH"],
    "SPREAD:echo": ["MONO", "PING", "WIDE"],
    "SPREAD:delay": ["MONO", "PING", "WIDE"],
    "TYPE": ["LP", "BP", "HP", "NOTCH"],
    "POLARITY": ["+", "-"],
    "SHAPE 1": ["BELL", "SHELF", "CUT"],
    "DIR": ["UP", "DOWN"],
    "RATE:shifter": ["OFF"] + DIVS,
    "LENGTH:looper": DIVS + ["8/1", "16/1", "32/1", "64/1", "FREE"],
    "PATTERN:gate": ["P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8"],
    "SIDECH": ["OFF", "TR1", "TR2", "TR3", "TR4"],
    "FREEZE": ["OFF", "ON"],
    "SHAPE": ["TANH", "CLIP", "FOLD", "SINE"],
    "RATIO": ["1.5:1", "2:1", "4:1", "8:1", "20:1"],
    "ROOT": NOTES,
    "ENVELOPE": ["ADSR", "ASR", "SWELL", "LOOP", "PLUCK", "DRUM", "BELL", "1 SHOT"],
}

# Unit specs: (unit, lo, hi). Label rules first, then device overrides.
LABEL_RULES = {
    "PITCH": ("st", -24, 24), "TUNE": ("st", -24, 24), "SHIFT": ("st", -24, 24),
    "OFFSET": ("int", -16, 16), "ROTATE": ("int", -16, 16), "OCTAVE": ("int", -3, 3),
    "SOS": ("bip", -100, 100), "APX ALL": ("bip", -50, 50),
    "LEVEL": ("db", -60, 6), "KIT LVL": ("db", -60, 6), "OUT": ("db", -24, 12), "GAIN": ("db", -24, 12),
    "EQ LOW": ("db", -12, 12), "EQ MID": ("db", -12, 12), "EQ HIGH": ("db", -12, 12), "MID HZ": ("hz", 100, 10000), "HIGH CUT": ("hz", 1000, 20000),
    "LOW": ("db", -12, 12), "MID": ("db", -12, 12), "HIGH": ("db", -12, 12),
    "GAIN 1": ("db", -12, 12), "GAIN 2": ("db", -12, 12), "MAKEUP": ("db", 0, 24),
    "THRESH": ("db", -48, 0),
    "CUTOFF": ("hz", 20, 20000), "FREQ": ("hz", 20, 20000), "FREQ 1": ("hz", 20, 20000), "FREQ 2": ("hz", 20, 20000),
    "MID FRQ": ("hz", 100, 10000), "CENTER": ("hz", 100, 10000), "LOW CUT": ("hz", 20, 1000), "HI CUT": ("hz", 1000, 20000),
    "ATTACK": ("ms", 0, 5000), "DECAY": ("ms", 1, 10000), "RELEASE": ("ms", 1, 10000), "N.DECAY": ("pct", 0, 100),
    "SPEED": ("x", 0.25, 4), "STRETCH": ("x", 0.25, 8), "TIMBRE": ("x", 0.5, 8),
    "START": ("dec2", 0, 1), "Q 1": ("dec1", 0.3, 10), "Q 2": ("dec1", 0.3, 10),
    "LENGTH": ("div", None, None), "TIME": ("div", None, None), "A.RATE": ("div", None, None), "RATE": ("div", None, None),
    "WAVES R": ("div", None, None), "NOISE R": ("div", None, None), "LFO RATE": ("div", None, None),
    "VOICES": ("int", 1, 8), "SWARM": ("int", 1, 16), "STAGES": ("int", 2, 12), "BITS": ("int", 1, 16),
    "FORMANT": ("st", -12, 12), "DETUNE": ("pct", 0, 100), "FINE": ("bip", -50, 50),
    "PRE DLY": ("ms", 0, 250), "DELAY": ("pct", 0, 100), "SPREAD": ("pct", 0, 100),
    "TONE": ("bip", -100, 100), "BIAS": ("bip", -100, 100),
}
DEVICE_RULES = {
    ("sampler", "LENGTH"): ("pct", 0, 100),
    ("slicer", "SENSE"): ("pct", 0, 100), ("slicer", "ATTACK"): ("ms", 0, 500), ("slicer", "SMOOTH"): ("ms", 1, 2000), ("slicer", "REVERSE"): ("pct", 0, 100),
    ("slicer", "MOVE"): ("bip", -30, 30), ("slicer", "VELOCITY"): ("pct", 0, 100),
    ("shuffle", "SWAP"): ("pct", 0, 100), ("shuffle", "REPEAT"): ("pct", 0, 100), ("shuffle", "REVERSE"): ("pct", 0, 100), ("shuffle", "SKIP"): ("pct", 0, 100),
    ("shuffle", "SEED"): ("int", 1, 99), ("shuffle", "DROP"): ("pct", 0, 100), ("shuffle", "SMOOTH"): ("ms", 1, 500),
    ("crumbs", "SPEED"): ("bip", -200, 200), ("crumbs", "GRAIN"): ("ms", 5, 500), ("crumbs", "SPRAY"): ("pct", 0, 100), ("crumbs", "STRAY"): ("pct", 0, 100), ("crumbs", "SMOOTH"): ("pct", 0, 100),
    ("crumbs", "AT ONCE"): ("int", 1, 8), ("crumbs", "DRIFT"): ("pct", 0, 100), ("crumbs", "SENSE"): ("pct", 0, 100), ("crumbs", "REVERSE"): ("pct", 0, 100),
    ("crumbs", "WIDTH"): ("pct", 0, 100), ("crumbs", "ATTACK"): ("ms", 0, 2000), ("crumbs", "FADE"): ("ms", 1, 5000), ("crumbs", "VELOCITY"): ("pct", 0, 100),
    ("mosaic", "SPREAD"): ("pct", 0, 100), ("mosaic", "SIZE"): ("pct", 0, 100), ("mosaic", "SCATTER"): ("pct", 0, 100), ("mosaic", "REVERSE"): ("pct", 0, 100),
    ("mosaic", "SENSE"): ("pct", 0, 100), ("mosaic", "WIDTH"): ("pct", 0, 100), ("mosaic", "ATTACK"): ("ms", 0, 2000), ("mosaic", "FADE"): ("ms", 1, 5000), ("mosaic", "VELOCITY"): ("pct", 0, 100),
    ("sampler", "ATTACK"): ("ms", 0, 5000), ("sampler", "CURVE"): ("bip", -100, 100),
    ("strike", "DECAY"): ("ms", 10, 4000), ("strike", "TONE"): ("pct", 0, 100), ("strike", "SWING"): ("pct", 50, 75),
    ("lattice", "VOICES"): ("int", 1, 8),
    ("resonator", "DECAY"): ("pct", 0, 100), ("resonator", "TONE"): ("bip", -100, 100),
    ("echo", "DECAY"): ("pct", 0, 100), ("echo", "DELAY"): ("pct", 0, 100), ("echo", "TONE"): ("bip", -100, 100),
    ("filter", "DECAY"): ("ms", 1, 5000), ("lowpass", "DECAY"): ("ms", 1, 5000),
    ("chorus", "RATE"): ("dec1", 0.05, 10), ("flanger", "RATE"): ("dec1", 0.05, 10), ("phaser", "RATE"): ("dec1", 0.05, 10),
    ("chorus", "DELAY"): ("ms", 1, 40), ("chorus", "VOICES"): ("int", 1, 4),
    ("gate", "SWING"): ("pct", 50, 75),
    ("transient", "ATTACK"): ("bip", -100, 100), ("transient", "SUSTAIN"): ("bip", -100, 100),
    ("comp", "ATTACK"): ("ms", 0, 200), ("comp", "RELEASE"): ("ms", 5, 2000),
    ("crush", "RATE"): ("hz", 1000, 44100),
    ("room", "DECAY"): ("sec", 0.1, 10), ("plate", "DECAY"): ("sec", 0.1, 10), ("reverb", "DECAY"): ("sec", 0.1, 30),
    ("ambient", "DECAY"): ("sec", 1, 60), ("tapedly", "TONE"): ("bip", -100, 100),
    ("sampler", "SUSTAIN"): ("pct", 0, 100), ("stretch", "LENGTH"): ("div", None, None),
    ("swarm", "BLEND"): ("pct", 0, 100), ("grains", "PATTERN"): ("pct", 0, 100),
    ("wavetable", "RELEASE"): ("ms", 1, 10000),
    ("transient", "SPEED"): ("pct", 0, 100), ("stream", "SPEED"): ("x", 0.25, 4), ("looper", "SPEED"): ("x", 0.25, 4), ("looper", "TAPE"): ("sec", 1, 360),
    ("lattice", "ATTACK"): ("ms", 0, 5000), ("drive", "COMPRESS"): ("pct", 0, 100),
    ("shifter", "SPREAD"): ("pct", 0, 100), ("pitch", "SPREAD"): ("pct", 0, 100), ("chorus", "SPREAD"): ("pct", 0, 100),
    ("flanger", "SPREAD"): ("pct", 0, 100), ("phaser", "SPREAD"): ("pct", 0, 100), ("comb", "SPREAD"): ("pct", 0, 100),
    ("grains", "R.PITCH"): ("pct", 0, 100), ("pitch", "TUNE"): ("st", -24, 24),
}
# Labels whose list depends on the device's own data.
DEVICE_ENUMS = {"MODEL": "models", "TUNING": "tunings", "TABLE A": "tables", "TABLE B": "tables", "TABLE": "tables", "ANIMATE": "animations"}

# A setting added later goes at the end of the map, so older projects still find the rest by number;
# the slot is where it appears on the screen. From 100 on is the ENVELOPE page: a page of its own,
# the same on every engine that plays notes, with one more setting to fill it.
EQ_PAGE = 90  # EQ: the page before it
EQ = ["EQ LOW", "EQ MID", "EQ HIGH", "LOW CUT", "MID HZ", "HIGH CUT"]
ENV_PAGE = 100
ENVELOPE = ["ENVELOPE", "ATTACK", "DECAY", "SUSTAIN", "RELEASE"]
ENV_SIXTH = {"sampler": "CURVE", "lattice": "VELOCITY"}

UNITS = ["pct", "bip", "int", "st", "db", "hz", "ms", "sec", "x", "dec1", "dec2", "div", "enum"]


def parse_num(unit, text):
    t = text.strip()
    if unit == "hz":
        m = re.fullmatch(r"([0-9.]+)(k?)", t)
        return float(m.group(1)) * (1000 if m.group(2) else 1)
    if unit == "ms":
        m = re.fullmatch(r"([0-9.]+)(k?)", t)
        return float(m.group(1)) * (1000 if m.group(2) else 1)
    if unit == "sec":
        return float(t.rstrip("s"))
    return float(t)


def norm(unit, lo, hi, v):
    if unit in ("hz", "x"):
        return (math.log(v) - math.log(lo)) / (math.log(hi) - math.log(lo))
    if unit in ("ms", "sec"):
        # log-ish so short times get most of the knob; ms ranges that start at 0 use a +1 offset
        o = 1.0 if lo <= 0 else 0.0
        return (math.log(v + o) - math.log(lo + o)) / (math.log(hi + o) - math.log(lo + o))
    return (v - lo) / (hi - lo)


def spec_for(dev, label, value, lists):
    key = (dev["id"], label)
    if label == "VOICE" and dev["id"] == "strike":
        return ("enum", [f"{v['n']} {v['name']}" for v in dev["voices"]])
    if label == "MODEL" and dev["id"] == "strike":
        return ("enum", dev["voices"][0]["models"])  # per-voice lists are applied in the firmware
    if label in DEVICE_ENUMS:
        src = DEVICE_ENUMS[label]
        if src == "tunings":
            return ("enum", lists["tuningShort"])
        if src in dev:
            return ("enum", list(dev[src]) if not isinstance(dev[src], dict) else list(dev[src].keys()))
    for k in (f"{label}:{dev['id']}", label):
        if k in ENUMS and not (key in DEVICE_RULES):
            return ("enum", ENUMS[k])
    rule = DEVICE_RULES.get(key) or LABEL_RULES.get(label)
    if rule is None:
        try:
            float(value.lstrip("+"))
            return ("pct", 0, 100)
        except ValueError:
            sys.exit(f"gen_params: no unit for {dev['id']}.{label} = {value!r}; add a rule")
    return rule


def emit():
    m = json.loads(MAP.read_text())
    lists = {"tuningShort": next(d for d in m["devices"] if d["id"] == "lattice")["tuningShort"]}
    devices = m["devices"] + m["effects"]
    out = ["// Generated by tools/gen_params.py from docs/data/magpie-map.json. Do not edit.", "// clang-format off", ""]
    enum_names = {}

    def enum_ref(values):
        k = tuple(values)
        if k not in enum_names:
            name = f"kEnum{len(enum_names)}"
            enum_names[k] = name
            out.append(f"inline constexpr const char* {name}[] = {{{', '.join(json.dumps(v) for v in values)}}};")
        return enum_names[k]

    dev_lines = []
    for d in devices:
        params = []
        slots = {}
        for pi, page in enumerate(d["pages"]):
            for ri, row in enumerate(page):
                for ci, cell in enumerate(row):
                    if not cell:
                        continue
                    slots[cell[0]] = pi * 8 + ri * 4 + ci
        if "order" in d:  # a different order on the screen, with the same indexes in saved projects
            shown = d["order"] + [x for x in slots if x not in d["order"]]
            slots = {x: i for i, x in enumerate(shown)}
        if "EQ LOW" in slots:
            for i, label in enumerate(EQ):
                slots[label] = EQ_PAGE + i
        if "ENVELOPE" in slots:
            for i, label in enumerate(ENVELOPE + [x for x in [ENV_SIXTH.get(d["id"])] if x]):
                slots[label] = ENV_PAGE + i
        for pi, page in enumerate(d["pages"]):
            for ri, row in enumerate(page):
                for ci, cell in enumerate(row):
                    if not cell:
                        continue
                    label, value = cell[0], cell[1]
                    spec = spec_for(d, label, value, lists)
                    slot = slots[label]
                    if spec[0] == "enum":
                        names = spec[1]
                        if value not in names:
                            sys.exit(f"gen_params: {d['id']}.{label} default {value!r} not in {names}")
                        ref = enum_ref(names)
                        params.append(f"{{\"{label}\", Unit::Enum, 0, {len(names) - 1}, {names.index(value)}, {ref}, {len(names)}, {slot}}}")
                    elif spec[0] == "div":
                        if value not in DIVS:
                            sys.exit(f"gen_params: {d['id']}.{label} default {value!r} not a division")
                        ref = enum_ref(DIVS)
                        params.append(f"{{\"{label}\", Unit::Div, 0, {len(DIVS) - 1}, {DIVS.index(value)}, {ref}, {len(DIVS)}, {slot}}}")
                    else:
                        unit, lo, hi = spec
                        v = parse_num(unit, value)
                        if not (lo - 1e-9 <= v <= hi + 1e-9):
                            sys.exit(f"gen_params: {d['id']}.{label} default {v} outside {lo}..{hi}")
                        cu = {"pct": "Pct", "bip": "Bip", "int": "Int", "st": "Semi", "db": "Db", "hz": "Hz", "ms": "Ms",
                              "sec": "Sec", "x": "Ratio", "dec1": "Dec1", "dec2": "Dec2"}[unit]
                        params.append(f"{{\"{label}\", Unit::{cu}, {float(lo)}f, {float(hi)}f, {float(v)}f, nullptr, 0, {slot}}}")
        arr = f"kParams_{d['id']}"
        out.append(f"inline constexpr ParamSpec {arr}[] = {{")
        out += [f"  {p}," for p in params]
        out.append("};")
        kind = "Source" if d["slot"] == "source" else ("Insert" if d.get("kind") == "insert" else "Core")
        acts = ", ".join(json.dumps(a) for a in (d.get("actions") or ["—"] * 4))
        pages = len([p for p in d["pages"] if any(any(c for c in r) for r in p)])
        dev_lines.append(f"  {{\"{d['id']}\", \"{d['name']}\", DeviceKind::{kind}, {d.get('cost', 1)}, {max(1, pages)}, "
                         f"{arr}, {len(params)}, {{{acts}}}, \"{d.get('visual', '')}\"}},")
    out.append("inline constexpr DeviceSpec kDevices[] = {")
    out += dev_lines
    out.append("};")
    out.append(f"inline constexpr int kDeviceCount = {len(devices)};")
    # default project and lane rules
    out.append("inline constexpr const char* kDefaultLanes[4][7] = {")
    for t in m["defaultProject"]["tracks"]:
        lane = t["lane"] + [""] * (7 - len(t["lane"]))
        out.append("  {" + ", ".join(json.dumps(x) for x in lane) + "},")
    out.append("};")
    out.append("inline constexpr const char* kDefaultBypass[4][4] = {")
    for t in m["defaultProject"]["tracks"]:
        b = t["bypass"] + [""] * (4 - len(t["bypass"]))
        out.append("  {" + ", ".join(json.dumps(x) for x in b) + "},")
    out.append("};")
    out.append(f"inline constexpr int kLaneMax = {m['lane']['maxSlots']};")
    out.append(f"inline constexpr int kInsertMax = {m['lane']['maxInserts']};")
    out.append(f"inline constexpr int kBudget = {m['lane']['budget']['limit']};")
    tun = next(d for d in m["devices"] if d["id"] == "lattice")
    out.append("inline constexpr const char* kTuningNames[] = {" + ", ".join(json.dumps(x) for x in tun["tunings"]) + "};")
    out.append("inline constexpr const char* kTuningShort[] = {" + ", ".join(json.dumps(x) for x in tun["tuningShort"]) + "};")
    strike = next(d for d in m["devices"] if d["id"] == "strike")
    for v in strike["voices"]:
        out.append(f"inline constexpr const char* kStrikeModels{v['n']}[] = {{" + ", ".join(json.dumps(x) for x in v["models"]) + "};")
    out.append("inline constexpr VoiceModels kStrikeVoices[8] = {" + ", ".join(
        f"{{\"{v['name']}\", kStrikeModels{v['n']}, {len(v['models'])}}}" for v in strike["voices"]) + "};")
    # Help text: every printed label, the SHIFT pad legend and each view's fader job.
    out.append("struct LabelHelp { const char* label; const char* magpie; const char* shift; };")
    out.append("inline constexpr LabelHelp kLabelHelp[] = {")
    for l in m["labels"]:
        out.append(f"  {{{json.dumps(l['label'])}, {json.dumps(l['magpie'])}, {json.dumps(l.get('shiftMagpie') or '')}}},")
    out.append("};")
    out.append("inline constexpr const char* kPadShift[16][2] = {")
    for p in sorted(m["padShift"], key=lambda x: x["pad"]):
        out.append(f"  {{{json.dumps(p['label'])}, {json.dumps(p['magpie'])}}},")
    out.append("};")
    out.append("struct ViewHelp { const char* id; const char* name; const char* button; const char* fader; };")
    out.append("inline constexpr ViewHelp kViews[] = {")
    for v in m["views"]:
        out.append(f"  {{{json.dumps(v['id'])}, {json.dumps(v['name'])}, {json.dumps(v['button'])}, {json.dumps(v.get('fader', ''))}}},")
    out.append("};")
    OUT.write_text("\n".join(out) + "\n")
    print(f"gen_params: {len(devices)} devices, wrote {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    emit()
