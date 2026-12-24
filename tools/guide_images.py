#!/usr/bin/env python3
"""Doubles the simulator's guide screens (nearest neighbour, so pixels stay sharp)
and copies them into docs/img for docs/00-getting-started.md."""
import sys
from pathlib import Path
from PIL import Image

src, dst = Path(sys.argv[1]), Path(sys.argv[2])
dst.mkdir(parents=True, exist_ok=True)
for old in dst.glob("start-*.png"):
    old.unlink()
# start-*: the walkthrough. flow-*: STEPS further in; only the ones a page shows
for p in sorted([*src.glob("start-*.png"), src / "flow-write.png", src / "flow-values.png"]):
    im = Image.open(p).convert("RGB")
    im.resize((im.width * 2, im.height * 2), Image.NEAREST).save(dst / p.name, optimize=True)
    print(p.name)
