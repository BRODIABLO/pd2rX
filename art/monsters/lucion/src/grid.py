# Front (x/z) and side (y/z) point projections of mesh.npz on a labelled 0.5-unit grid, for reading joint positions.
# General helper. py grid.py mesh.npz out.png [px_per_unit]
import sys, numpy as np
from PIL import Image, ImageDraw
d = np.load(sys.argv[1]); V = d["verts"]; S = float(sys.argv[3]) if len(sys.argv) > 3 else 60
lo, hi = V.min(0) - 0.5, V.max(0) + 0.5
def panel(i, j, flip=False):
    w, h = int((hi[i] - lo[i]) * S), int((hi[j] - lo[j]) * S)
    im = Image.new("RGB", (w, h), (20, 20, 22)); dr = ImageDraw.Draw(im)
    X = lambda x: (x - lo[i]) * S; Z = lambda z: h - (z - lo[j]) * S
    for g in np.arange(np.ceil(lo[i] * 2) / 2, hi[i], 0.5):
        dr.line([(X(g), 0), (X(g), h)], fill=(70, 70, 90) if g % 1 else (120, 120, 150)); dr.text((X(g) + 2, 2), "%g" % g, fill=(200, 200, 90))
    for g in np.arange(np.ceil(lo[j] * 2) / 2, hi[j], 0.5):
        dr.line([(0, Z(g)), (w, Z(g))], fill=(70, 70, 90) if g % 1 else (120, 120, 150)); dr.text((2, Z(g) + 2), "%g" % g, fill=(200, 200, 90))
    o = np.argsort(V[:, 1 if i == 0 else 0])[::-1]      # far points first
    dep = V[:, 1 if i == 0 else 0]; t = (dep - dep.min()) / np.ptp(dep)
    for k in o[::2]:
        c = int(90 + 165 * (1 - t[k])); dr.point((X(V[k, i]), Z(V[k, j])), fill=(c, c, c))
    return im
a, b = panel(0, 2), panel(1, 2)
out = Image.new("RGB", (a.width + b.width + 10, max(a.height, b.height)), (0, 0, 0)); out.paste(a, (0, 0)); out.paste(b, (a.width + 10, 0))
out.save(sys.argv[2]); print(out.size, V.min(0).round(2), V.max(0).round(2))
