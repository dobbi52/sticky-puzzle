"""Generate 1-bit (thresholded) VLW font headers for Seeed_GFX2 smooth fonts.
usage: make_vlw.py <ttc> <index> <size> <name> <out.h> (--chars STR | --scan DIR) [--ascii]
"""
import sys, os, re, argparse, struct
from PIL import Image, ImageDraw, ImageFont

ap = argparse.ArgumentParser()
ap.add_argument("ttc"); ap.add_argument("index", type=int); ap.add_argument("size", type=int)
ap.add_argument("name"); ap.add_argument("out")
ap.add_argument("--chars", default="")
ap.add_argument("--scan", default=None)
ap.add_argument("--ascii", action="store_true")
ap.add_argument("--threshold", type=int, default=110)
a = ap.parse_args()

chars = set(a.chars)
if a.ascii:
    chars |= {chr(c) for c in range(32, 127)}
if a.scan:
    for root, _, files in os.walk(a.scan):
        if "fonts" in root.split(os.sep):
            continue
        for f in files:
            if f.endswith((".ino", ".cpp", ".h")):
                txt = open(os.path.join(root, f), encoding="utf-8").read()
                # only characters inside string literals
                for lit in re.findall(r'"((?:[^"\\]|\\.)*)"', txt):
                    chars |= {c for c in lit if ord(c) > 126}
chars = sorted(c for c in chars if ord(c) < 0x10000)

font = ImageFont.truetype(a.ttc, a.size, index=a.index)
fam = font.getname()
glyphs = []
max_asc = 1; max_desc = 0
for ch in chars:
    if ch == " ":
        adv = round(font.getlength(" "))
        glyphs.append((ord(ch), 0, 0, adv, 0, 0, b""))
        continue
    x0, y0, x1, y1 = font.getbbox(ch, anchor="ls")
    w, h = x1 - x0, y1 - y0
    adv = round(font.getlength(ch))
    if w <= 0 or h <= 0:
        glyphs.append((ord(ch), 0, 0, adv, 0, 0, b"")); continue
    assert w < 256 and h < 256, (ch, w, h)
    im = Image.new("L", (w, h), 0)
    ImageDraw.Draw(im).text((-x0, -y0), ch, font=font, fill=255, anchor="ls")
    bm = bytes(255 if p >= a.threshold else 0 for p in im.getdata())
    dY = -y0; dX = x0
    max_asc = max(max_asc, dY); max_desc = max(max_desc, h - dY)
    glyphs.append((ord(ch), h, w, adv, dY, dX, bm))

def i32(v): return struct.pack(">i", v)
data = bytearray()
data += i32(len(glyphs)) + i32(11) + i32(a.size) + i32(0) + i32(max_asc) + i32(max(1, max_desc))
for (u, h, w, adv, dY, dX, _) in glyphs:
    data += i32(u) + i32(h) + i32(w) + i32(adv) + i32(dY) + i32(dX) + i32(0)
for g in glyphs:
    data += g[6]
with open(a.out, "w") as f:
    f.write(f"// Generated from {fam[0]} {fam[1]} {a.size}px, {len(glyphs)} glyphs. SIL Open Font License.\n#pragma once\n#include <pgmspace.h>\n")
    f.write(f"const uint8_t {a.name}[] PROGMEM = {{\n")
    for i in range(0, len(data), 24):
        f.write(",".join(str(b) for b in data[i:i+24]) + ",\n")
    f.write("};\n")
print(a.name, fam, len(glyphs), "glyphs", len(data), "bytes")
