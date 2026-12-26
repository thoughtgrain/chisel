#!/usr/bin/env python3
"""Put firmware/modules/* into the prototype's page, so its editor starts from the same files as the card.

Usage: python3 tools/web_modules.py
"""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent / "firmware"
FIRST = ["first.syn", "first.efx", "marimba.syn", "choir.syn", "bigroom.efx", "telephone.efx", "kalimba.syn"]
files = FIRST + sorted(p.name for p in (ROOT / "modules").iterdir() if p.name not in FIRST)


def label(text, name):
    m = re.search(r"^name\s+(.+)$", text, re.M)
    return (m[1].strip().capitalize() if m else name) + {".efx": " (effect)", ".drm": " (one drum)"}.get(Path(name).suffix, "")


items = []
for n in files:
    t = (ROOT / "modules" / n).read_text()
    items.append({"file": n, "label": label(t, n), "text": t})
page = ROOT / "web/index.html"
s = page.read_text()
body = json.dumps(items, ensure_ascii=False).replace("</", "<\\/")
s = re.sub(r"/\*MODULES\*/.*?/\*END\*/", lambda _: f"/*MODULES*/const MODULES = {body};/*END*/", s, flags=re.S)
page.write_text(s)
print(f"web_modules: {len(items)} files")
