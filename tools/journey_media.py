#!/usr/bin/env python3
"""The song's screens (doubled, pixels kept sharp) and recordings (as MP3), from
`make journey` into docs/img and docs/audio for the song and for the pages about synths and effects from files. Only what the pages use.

Usage: python3 tools/journey_media.py build/journey build/files docs"""
import re
import subprocess
import sys
from pathlib import Path
from PIL import Image

song, files, docs = (Path(a) for a in sys.argv[1:4])
(docs / "audio").mkdir(exist_ok=True)
SETS = [("track", song, ["16-a-whole-track.md"]), ("own", files, ["13-modules.md", "17-phase-bend.md", "18-duck-echo.md"])]
for prefix, src, pages in SETS:
    if not src.exists():
        continue
    page = "".join((docs / p).read_text() for p in pages)
    keep = {"own-phase-shapes.png"}  # drawn by tools/phase_picture.py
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
        [wav] = src.glob(f"[0-9]*-{name}.wav")
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wav, "-b:a", "192k", docs / "audio" / f"{prefix}-{name}.mp3"], check=True)
print("journey: done")
