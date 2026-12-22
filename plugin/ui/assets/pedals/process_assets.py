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
    "sub-oitava":  ((0.258, 0.122, 0.744, 0.912), 512),  # v3: straight-on brown compact
    "bass-synth":  ((0.005, 0.004, 0.998, 0.994), 512),  # v3: straight-on, full frame
    "empurrao":    ((0.168, 0.078, 0.832, 0.897), 512),  # v3: straight-on yellow
    "tom-forte":   ((0.020, 0.018, 0.973, 0.985), 512),  # v3: straight-on, full enclosure
    "equalizador": ((0.185, 0.115, 0.815, 0.935), 512),
    "roedor":      ((0.160, 0.140, 0.855, 0.915), 512),
    "head-300":    ((0.030, 0.200, 0.935, 0.855), 900),
    # Phase 7 cabinets: photorealistic art per voice, each at its own
    # format (mic drawn in code, following the Mic knob; the fridge
    # source had a baked mic clone-stamped out, see FASE7.md).
    "caixa-geladeira": ((0.200, 0.120, 0.800, 0.885), 448),
    "caixa-db":        ((0.170, 0.175, 0.835, 0.865), 384),
    "caixa-italiana":  ((0.110, 0.110, 0.890, 0.910), 384),
    "caixa-1x15":      ((0.090, 0.170, 0.900, 0.835), 384),
    "caixa-di":        ((0.130, 0.350, 0.880, 0.825), 384),
    "caixa-ir":        ((0.170, 0.175, 0.835, 0.865), 384),
}
SRC_NAMES = {"caixa-geladeira": "caixa-geladeira-sem-mic",
             "bass-synth": "bass-synth-v3", "tom-forte": "tom-forte-v3",
             "sub-oitava": "sub-oitava-v3", "empurrao": "empurrao-v3"}
# Paint-out patches in source fractions (x0,y0,x1,y1, colour): the
# v3 Tom Forte art still carried a (R) after the nameplate text and
# a black square at the bottom-right corner; both painted out here
# (phase 8 check -- they were NOT already removed in the source).
PATCHES = {"tom-forte": [(0.718, 0.902, 0.748, 0.928, (17, 22, 26)),
                         (0.845, 0.913, 0.892, 0.961, (18, 23, 26))]}

for name, ((l, t, r, b), max_dim) in ASSETS.items():
    im = Image.open(os.path.join(SRC, SRC_NAMES.get(name, name) + ".png")).convert("RGB")
    for (px0, py0, px1, py1, colour) in PATCHES.get(name, []):
        # Noise fill matched to the surrounding mean, so the patch
        # does not read as a flat square on the textured enclosure.
        import random
        rng = random.Random(7)
        px = im.load()
        for yy in range(int(py0 * im.height), int(py1 * im.height)):
            for xx in range(int(px0 * im.width), int(px1 * im.width)):
                n = rng.randint(-7, 7)
                px[xx, yy] = tuple(max(0, min(255, c + n)) for c in colour)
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
