"""Iskatu's carved symbol scars as a front-projected mask (chest and arms only; original marks).

  py -3 glyphs.py joints.json symbols.png

The image covers x -3.2..3.2, z 3.8..8.0 in Blender space (x right = character's left), 240 px per unit.
White = scar line. Glyphs are built from strokes: bars, chevrons, rings with ticks, forks.
"""
import json
import math
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

J = json.load(open(sys.argv[1]))
PPU, X0, Z0, W, H = 240, -3.2, 3.8, 6.4, 4.2
im = Image.new("L", (int(W * PPU), int(H * PPU)), 0)
d = ImageDraw.Draw(im)


def px(x, z):
    return ((x - X0) * PPU, (Z0 + H - z) * PPU)


def line(pts, w=0.024):
    d.line([px(*p) for p in pts], fill=255, width=max(2, int(w * PPU)), joint="curve")


def glyph(kind, cx, cz, s, ang=0.0):
    """One mark centred at (cx, cz), size s, rotated by ang (radians)."""
    ca, sa = math.cos(ang), math.sin(ang)
    R = lambda x, z: (cx + s * (x * ca - z * sa), cz + s * (x * sa + z * ca))
    if kind == "chevron":
        line([R(-0.5, 0.3), R(0, -0.3), R(0.5, 0.3)])
    elif kind == "fork":
        line([R(0, -0.5), R(0, 0.1)]); line([R(-0.4, 0.5), R(0, 0.1), R(0.4, 0.5)])
    elif kind == "ring":
        pts = [R(0.35 * math.cos(t), 0.35 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 25)]
        line(pts)
        for t in (0.5 * math.pi, 1.5 * math.pi):
            line([R(0.35 * math.cos(t), 0.35 * math.sin(t)), R(0.6 * math.cos(t), 0.6 * math.sin(t))])
    elif kind == "bars":
        for k in (-0.3, 0, 0.3):
            line([R(-0.35, k), R(0.35, k + 0.08)])
    elif kind == "eye":
        line([R(-0.55, 0), R(0, 0.3), R(0.55, 0), R(0, -0.3), R(-0.55, 0)]); line([R(0, -0.12), R(0, 0.12)])


# chest: sternum emblem and a mirrored pair on the pecs
glyph("eye", 0.0, 6.55, 0.75)
glyph("fork", 0.0, 5.7, 0.55)
for sx in (-1, 1):
    glyph("chevron", 0.72 * sx, 6.85, 0.5, 0.35 * sx)
    glyph("bars", 0.62 * sx, 5.25, 0.45, -0.2 * sx)
# arms: three marks along each upper arm and forearm, following the bone
for pre in ("L_", "R_"):
    for bone, kinds in (("DemonArm_UpperArm", ("ring", "chevron", "bars")), ("DemonArm_ForeArm", ("fork", "ring"))):
        (hx, _, hz), (tx, _, tz) = J[pre + bone]
        ang = math.atan2(tz - hz, tx - hx) + math.pi / 2
        for k, kind in enumerate(kinds):
            t = (k + 0.8) / (len(kinds) + 0.6)
            glyph(kind, hx + (tx - hx) * t, hz + (tz - hz) * t, 0.36, ang)
im = im.filter(ImageFilter.GaussianBlur(1.5))
im.save(sys.argv[2])
print("symbols", im.size)
