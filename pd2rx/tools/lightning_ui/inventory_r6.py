"""R6 Gothic engraving on the shared InventoryGridWidget tint and C swap tabs.

The two inventory layouts inherit the same local 980 x 392 tint. The equipment
wells, item layer, live labels and reward animation stay put.
"""
import argparse
import hashlib
import os
from pathlib import Path

import numpy as np
from PIL import Image

from finish_r6 import tab
from panels import load, UI, R
from inventory import SWAP, EXT, WIDTH, BACKGROUND

TINT = "panel/pd2r/inventory_charm_tint"
ART = "previews/pd2rX-Charm-Zone-Gothic-No-Lower-Ornament-R6.png"
SOURCE = "e17e464e75e6cd85dc50040044ba10bebf0f4114a70dfba8b782769f5f865333"
# Independently measured rail centres. Do not scale a rectangle containing
# sample cells, gold, locks, or the edge of the partial ordinary row.
XS = (101, 272, 444, 616, 788, 960, 1132, 1305, 1478, 1651, 1823)
YS = (45, 217, 389, 560, 732)


def tint(source, pitch, neutral):
    """Resolve only the warm engraving, beneath the live rail at every join."""
    art = np.asarray(source.convert("RGB"), dtype=np.float32)
    output = Image.new("RGBA", (10*pitch, 4*pitch), neutral)
    # The controller uses a slightly wider cell edge. Reserve the same margin
    # on desktop so the single tint sheet works for both layout families.
    inset = 4 if pitch == 98 else 2
    span = pitch-2*inset
    for j, (y, bottom) in enumerate(zip(YS, YS[1:])):
        for i, (x, right) in enumerate(zip(XS, XS[1:])):
            # Reject seven source pixels on each side, before filtering.
            piece = art[y+7:bottom-7, x+7:right-7]
            red, green, blue = piece.transpose(2, 0, 1)
            warmth = (red-blue-4)*2.3
            relief = (red-24)*.93
            metal = np.minimum(np.maximum(warmth, 0), np.maximum(relief, 0))
            metal = np.where((green > blue) & (metal > 2), metal, 0)
            signal = Image.fromarray(metal.astype('float32')).resize((span, span), R)
            strength = np.clip(np.asarray(signal)*1.09, 0, 74)
            # Encode the isolated relief in the existing translucent, subdued
            # taupe layer. Neutral pixels retain the exact native tint.
            tile = np.empty((span, span, 4), dtype=np.float32)
            tile[:, :, :3] = np.array(neutral[:3]) + strength[:, :, None]*[1.55, .97, .32]
            tile[:, :, 3] = neutral[3]+strength*1.14
            output.paste(Image.fromarray(tile.round().clip(0, 255).astype('uint8')),
                         (pitch*i+inset, pitch*j+inset))
    return output


def swap(pad, scale, size):
    """Keep the original native I/II order. The 8px mount area stays clear."""
    fw, h = WIDTH[pad]//scale, 48//scale
    result = Image.new("RGBA", size)
    assert size == (2*(fw+2), 56//scale)
    for n in range(2):
        active = n ^ int(pad)
        for half in range(2):
            face = tab((WIDTH[pad]//2, 48), "selected" if active == half else "normal")
            result.paste(face.resize((fw//2, h), R), (n*(fw+2) + half*fw//2, 0))
    return result


def clear_underlay(before, out):
    """The old desktop tabs extend beyond the four live Cosmetics widgets."""
    source = Path(os.environ["LIGHTNING_R6"])/"donors/materials/normalized-charcoal-stone.png"
    assert hashlib.sha256(source.read_bytes()).hexdigest() == "b6a9e4ea8eab100d97303c456114db45bec44d89577be55638fbacdececf9dc9"
    name = BACKGROUND[0][0]
    hd = load(before/UI/(name+EXT[0]))[1]
    rect = (247, 52, 930, 134)
    hd.paste(Image.open(source).convert("RGBA").crop(rect), rect[:2])
    for ext in EXT:
        rel = UI/(name+ext)
        raw, atlas, fw, count = load(before/rel)
        assert fw == atlas.width and count == 1
        body = hd.resize(atlas.size, R).tobytes()
        (out/rel).parent.mkdir(exist_ok=True, parents=True)
        (out/rel).write_bytes(raw[:40]+body+raw[40+len(body):])


def build(before, out):
    clear_underlay(before, out)
    path = Path(os.environ["LIGHTNING_R6"])/ART
    assert hashlib.sha256(path.read_bytes()).hexdigest() == SOURCE
    image = Image.open(path)
    assert image.size == (1914, 822)
    for key in (TINT, SWAP, SWAP+"_pad"):
        for scale, ext in enumerate(EXT, 1):
            rel = UI/(key+ext)
            raw, atlas, fw, n = load(before/rel)
            if key == TINT:
                assert (fw, n, atlas.size) == (980//scale, 1, (980//scale, 392//scale))
                level, neutral = max(atlas.getcolors(atlas.width*atlas.height))
                assert level > .90*fw*atlas.height and neutral[3] == 44
                result = tint(image, 98//scale, neutral)
            else:
                assert n == 2
                result = swap(key.endswith("_pad"), scale, atlas.size)
            body = result.tobytes()
            assert result.size == atlas.size
            (out/rel).parent.mkdir(exist_ok=True, parents=True)
            (out/rel).write_bytes(raw[:40]+body+raw[len(body)+40:])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    opts = parser.parse_args()
    build(opts.before, opts.out)
