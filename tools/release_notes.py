#!/usr/bin/env python3
"""A release's notes, from README's "What's new", so the list is only ever written once.

If there's a releases/v0.6.md it goes first: that's the place for an introduction.

Usage: python3 tools/release_notes.py v0.6 path/to/magpie-0.6-sd.zip > notes.md
Fails if README has nothing for that version, or the zip is another one.
"""
import hashlib
import re
import sys
from pathlib import Path

SITE = "https://thoughtgrain.github.io/magpie"
REPO = "https://github.com/thoughtgrain/magpie"
tag, zip_path = sys.argv[1], Path(sys.argv[2])
if not re.fullmatch(r"v\d+\.\d+(\.\d+)?", tag):
    sys.exit(f"{tag} isn't a version: it should look like v0.6 or v0.6.1")
if zip_path.name != f"magpie-{tag[1:]}-sd.zip":
    sys.exit(f"the tag is {tag} but the build made {zip_path.name}: change the version in firmware/Makefile, or the tag")
ROOT = Path(__file__).resolve().parent.parent
text = (ROOT / "README.md").read_text()
found = re.search(rf"^### {re.escape(tag)} ·[^\n]*\n(.*?)(?=^##)", text, re.M | re.S)
if not found:
    sys.exit(f"README has no \"### {tag} · …\" under What's new")
# in the repo a link to docs/08-x.md works; on a release page it wouldn't, so they go to the site
intro = ROOT / "releases" / f"{tag}.md"
whole = (intro.read_text().strip() + "\n\n" if intro.exists() else "") + found[1].strip()
body = re.sub(r"\]\(docs/([\w-]+)\.md(#[\w-]+)?\)", lambda m: f"]({SITE}/spec/{m[1]}/{m[2] or ''})", whole)
digest = hashlib.sha256(zip_path.read_bytes()).hexdigest()
print(f"""{body}

## Install it

1. Download **{zip_path.name}** below and unzip it.
2. Back up your card, then copy what's inside to the top of it.
3. Follow `MAGPIE-README.txt`, which has the steps for firmware 1.4, 1.3.0.12 and SampleBoot.

**Updating?** Replace `autorun.sh` and the `autorun` folder. Don't replace your `MAGPIE` folder, or your projects go with it: copy what you want from the new one into it.

Unofficial, and at your own risk: it can void your warranty. MAGPIE runs from the card and never writes to the unit's flash. Remove the card and the unit is as Akai made it.

[Try it in your browser]({SITE}/play/) · [Docs]({SITE}/spec/) · [Report a problem]({REPO}/issues)

SHA-256 of the zip: `{digest}`""")
