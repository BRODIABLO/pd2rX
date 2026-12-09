"""Crop a reference to a box and give it alpha from the flat background (colour distance to the corner colour),
largest component only, holes filled. TripoSG input.

  py -3 crop_rgba.py ref.webp x0 y0 x1 y1 out.png [thr]
"""
import sys
import numpy as np
from PIL import Image, ImageFilter
from scipy import ndimage
src, (x0, y0, x1, y1), out = sys.argv[1], map(int, sys.argv[2:6]), sys.argv[6]
thr = float(sys.argv[7]) if len(sys.argv) > 7 else 28
im = np.asarray(Image.open(src).convert("RGB")).astype(float)
bg = np.median(np.concatenate([im[:8, :8].reshape(-1, 3), im[:8, -8:].reshape(-1, 3)]), 0)
c = im[y0:y1, x0:x1]
# the blue glow halo over the grey background is not body: weight blue excess down
dist = np.linalg.norm(c - bg, axis=2) - 0.6 * np.clip(c[..., 2] - c[..., 0] - 25, 0, None)
m = dist > thr
lab, n = ndimage.label(m)
if n:
    m = lab == (np.argmax(ndimage.sum(m, lab, range(1, n + 1))) + 1)
m = ndimage.binary_fill_holes(ndimage.binary_opening(m, iterations=1))
a = Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.0))
o = Image.fromarray(c.astype(np.uint8)).convert("RGBA"); o.putalpha(a); o.save(out)
print(out, o.size, "bg", bg.round(), "fg %.2f" % m.mean())
