#!/usr/bin/env python3
"""The four ways PHASE BEND reads a sine wave, for docs/17-phase-bend.md: docs/img/own-phase-shapes.png."""
import math
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
W, ROW, INK, DIM, FAINT = 1280, 250, "#E9E6DC", "#9D9B95", "#3A3936"
im = Image.new("RGB", (W, 70 + 4 * ROW + 20), "#0A0A0A")
d = ImageDraw.Draw(im)
fonts = sorted(ROOT.glob("site/node_modules/@fontsource/jetbrains-mono/files/jetbrains-mono-latin-400-normal.woff*"))
try:
    font = ImageFont.truetype(str(fonts[0]), 26)
except Exception:
    font = ImageFont.load_default(26)
quick = 0.16

def saw(p): return p * 0.5 / (quick / 2) if p < quick / 2 else 0.5 + (p - quick / 2) * 0.5 / (1 - quick / 2)
def square(p): h = math.floor(p * 2); return (h + min((p * 2 - h) / quick, 1)) / 2
def pulse(p): return min(p / quick, 1)
def reso(p): return p * 6

d.text((210, 22), "HOW FAR ALONG THE SINE", font=font, fill=DIM)
d.text((760, 22), "WHAT COMES OUT", font=font, fill=DIM)
for r, (name, f) in enumerate([("SAW", saw), ("SQUARE", square), ("PULSE", pulse), ("RESO", reso)]):
    top, h = 80 + r * ROW, ROW - 50
    d.text((30, top + h / 2 - 16), name, font=font, fill=INK)
    x0, w = 210, 420
    d.rectangle([x0, top, x0 + w, top + h], outline=FAINT, width=2)
    for k in range(0, w, 12):  # steady speed
        d.ellipse([x0 + k - 2, top + h - k / w * h - 2, x0 + k + 2, top + h - k / w * h + 2], fill=DIM)
    last = None
    for k in range(w + 1):
        v = f(min(k / w, 0.99999))
        v = v % 1 if name == "RESO" else v
        at = (x0 + k, top + h - v * h)
        if last and not (name == "RESO" and at[1] - last[1] > h / 2):
            d.line([last, at], fill=INK, width=4)
        last = at
    x0, w = 760, 480
    d.rectangle([x0, top, x0 + w, top + h], outline=FAINT, width=2)
    d.line([(x0, top + h / 2), (x0 + w, top + h / 2)], fill=FAINT, width=2)
    pts = []
    for k in range(w * 2 + 1):
        p = (k / 2 / w * 2) % 1
        y = (1 - math.cos(2 * math.pi * f(p))) * (1 - p) - 0.75 if name == "RESO" else -math.cos(2 * math.pi * f(p))
        pts.append((x0 + k / 2, top + h / 2 - y * h * 0.42))
    d.line(pts, fill=INK, width=4)
im.save(ROOT / "docs/img/own-phase-shapes.png")
print("phase_picture: done")
