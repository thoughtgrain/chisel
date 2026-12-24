#!/usr/bin/env python3
"""Point every link at the repository's name: tools/set_home.py magpie

The site's address has the repository's name in it, and GitHub Pages doesn't redirect
from an old one. Run this right after renaming the repository, then build and publish."""
import re
import subprocess
import sys
from pathlib import Path

if len(sys.argv) != 2 or not re.fullmatch(r"[a-z0-9-]+", sys.argv[1]):
    sys.exit(__doc__)
ROOT, new = Path(__file__).resolve().parent.parent, sys.argv[1]
OLD = r"(?:chisel|magpie)"
RULES = [(rf"(thoughtgrain\.github\.io/){OLD}\b", rf"\g<1>{new}"), (rf"(github\.com/thoughtgrain/){OLD}\b", rf"\g<1>{new}"),
         (rf"(?<![\w.])/{OLD}/(spec|docs)\b", rf"/{new}/\1"), (rf"\\/{OLD}\\/spec", rf"\\/{new}\\/spec")]
for name in subprocess.run(["git", "grep", "-lIE", "chisel|magpie"], cwd=ROOT, capture_output=True, text=True, check=True).stdout.split("\n"):
    if not name or name == "tools/set_home.py":
        continue
    p = ROOT / name
    was = now = p.read_text()
    for a, b in RULES:
        now = re.sub(a, b, now)
    if now != was:
        p.write_text(now)
        print(name)
