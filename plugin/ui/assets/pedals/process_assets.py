#!/usr/bin/env python3
"""Crop/feather/resize the approved pedal artwork for embedding.

Source art: ~/workspace/vst-baixo/assets-pedais/*.png (generated, dark
non-transparent background). Each pedal is cropped to its enclosure
(fractions below, verified visually), given a feathered alpha edge so
no dark rectangle shows on the board, resized, and saved next to this
script. Control positions in PedalboardView.cpp are mapped through
these same crop fractions.
"""
from PIL import Image, ImageDraw, ImageFilter
import os

SRC = os.path.expanduser("~/workspace/vst-baixo/assets-pedais")
DST = os.path.dirname(os.path.abspath(__file__))

# name: (crop fractions l,t,r,b of source, max dimension px)
ASSETS = {
    "afinador":    ((0.220, 0.135, 0.780, 0.885), 512),
    "compressor":  ((0.240, 0.135, 0.775, 0.850), 512),
    "sub-oitava":  ((0.245, 0.115, 0.805, 0.825), 512),
    "bass-synth":  ((0.050, 0.140, 0.950, 0.860), 720),
    "empurrao":    ((0.110, 0.060, 0.890, 0.975), 512),
    "tom-forte":   ((0.070, 0.095, 0.945, 0.830), 720),
    "equalizador": ((0.185, 0.115, 0.815, 0.935), 512),
    "roedor":      ((0.160, 0.140, 0.855, 0.915), 512),
    "head-300":    ((0.030, 0.200, 0.935, 0.855), 900),
}

for name, ((l, t, r, b), max_dim) in ASSETS.items():
    im = Image.open(os.path.join(SRC, name + ".png")).convert("RGB")
    box = (int(l * im.width), int(t * im.height), int(r * im.width), int(b * im.height))
    im = im.crop(box)
    scale = min(1.0, max_dim / max(im.size))
    if scale < 1.0:
        im = im.resize((round(im.width * scale), round(im.height * scale)), Image.LANCZOS)
    # Feathered rounded alpha: solid inside, fading at the very edge so
    # the dark photo background blends into the board (#232529).
    alpha = Image.new("L", im.size, 0)
    d = ImageDraw.Draw(alpha)
    feather = max(3, round(min(im.size) * 0.012))
    d.rounded_rectangle([feather, feather, im.width - feather, im.height - feather],
                        radius=round(min(im.size) * 0.045), fill=255)
    alpha = alpha.filter(ImageFilter.GaussianBlur(feather * 0.7))
    out = im.convert("RGBA")
    out.putalpha(alpha)
    path = os.path.join(DST, name + ".png")
    out.save(path, optimize=True)
    print(name, out.size, os.path.getsize(path) // 1024, "KB")
