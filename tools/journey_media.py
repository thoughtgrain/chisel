#!/usr/bin/env python3
"""The song's screens (doubled, pixels kept sharp) and recordings (as MP3), from
`make journey` into docs/img and docs/audio for docs/16-a-whole-track.md. Only what the page uses."""
import re
import subprocess
import sys
from pathlib import Path
from PIL import Image

src, docs = Path(sys.argv[1]), Path(sys.argv[2])
page = (docs / "16-a-whole-track.md").read_text()
(docs / "audio").mkdir(exist_ok=True)
for old in [*docs.glob("img/track-*.png"), *docs.glob("audio/track-*.mp3")]:
    old.unlink()
for name in sorted(set(re.findall(r"img/track-([\w-]+)\.png", page))):
    [shot] = src.glob(f"track-[0-9][0-9]-{name}.png")
    im = Image.open(shot).convert("RGB")
    im.resize((im.width * 2, im.height * 2), Image.NEAREST).save(docs / "img" / f"track-{name}.png")
for name in sorted(set(re.findall(r"audio/track-([\w-]+)\.mp3", page))):
    [wav] = src.glob(f"[0-9]*-{name}.wav")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wav, "-b:a", "192k", docs / "audio" / f"track-{name}.mp3"], check=True)
print("journey: done")
