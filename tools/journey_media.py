#!/usr/bin/env python3
"""The song's screens (doubled, pixels kept sharp) and recordings (as MP3), from
`make journey` into docs/img and docs/audio for the song and for the pages about synths and effects from files. Only what the pages use.

Usage: python3 tools/journey_media.py build/journey docs blues     one or more of track files kit slicers techno blues"""
import re
import subprocess
import sys
from pathlib import Path
from PIL import Image

made, docs, only = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3:]
(docs / "audio").mkdir(exist_ok=True)
SETS = [("track", "track", ["16-a-whole-track.md"]), ("own", "files", ["13-modules.md", "17-phase-bend.md", "18-duck-echo.md"]), ("kit", "kit", ["04-navigation.md", "08-instruments.md"]), ("rave", "techno", ["19-break-in.md"]), ("blue", "blues", ["20-blue-magpie.md"]), ("cut", "slicers", ["04-navigation.md", "08-instruments.md"])]
for prefix, name_of, pages in SETS:
    if name_of not in only:  # the others stay exactly as they are
        continue
    src = made / name_of
    page = "".join((docs / p).read_text() for p in pages)
    keep = {"own-phase-four.png"}  # made below
    for old in [*docs.glob(f"img/{prefix}-*.png"), *docs.glob(f"audio/{prefix}-*.mp3")]:
        if old.name not in keep:
            old.unlink()
    for name in sorted(set(re.findall(rf"img/{prefix}-([\w-]+)\.png", page))):
        if f"{prefix}-{name}.png" in keep:
            continue
        [shot] = src.glob(f"{prefix}-[0-9][0-9]-{name}.png")
        im = Image.open(shot).convert("RGB")
        im.resize((im.width * 2, im.height * 2), Image.NEAREST).save(docs / "img" / f"{prefix}-{name}.png")
    for name in sorted(set(re.findall(rf"audio/{prefix}-([\w-]+)\.mp3", page))):
        [wav] = [w for w in src.glob("*.wav") if re.fullmatch(rf"\d+-{name}", w.stem)]
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wav, "-b:a", "192k", docs / "audio" / f"{prefix}-{name}.mp3"], check=True)
files = made / "files"
waves = [files / f for n in ("saw", "square", "pulse", "reso") for f in sorted(p.name for p in files.glob(f"own-[0-9][0-9]-phase-{n}.png"))]
if "files" in only and len(waves) == 4:  # PHASE BEND's four, only the pictures, two by two
    box = (4, 42, 316, 108)
    w, h, gap = (box[2] - box[0]) * 2, (box[3] - box[1]) * 2, 24
    sheet = Image.new("RGB", (w * 2 + gap * 3, h * 2 + gap * 3), "#0A0A0A")
    for i, f in enumerate(waves):
        sheet.paste(Image.open(f).convert("RGB").crop(box).resize((w, h), Image.NEAREST), (gap + i % 2 * (w + gap), gap + i // 2 * (h + gap)))
    sheet.save(docs / "img/own-phase-four.png")
print("journey: done")
