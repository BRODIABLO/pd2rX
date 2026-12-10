# The body set's metal from its albedo: the generator's body metal is flat (~0.67 everywhere), so metal = tarnished gold
# by hue (warm, saturated, not red). Lucion's only metal is the gold armour. py gold_metal.py albedo.png out.png
import sys, numpy as np
from PIL import Image, ImageFilter
a = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(float) / 255
r, g, b = a[..., 0], a[..., 1], a[..., 2]
s = lambda x, lo, hi: np.clip((x - lo) / (hi - lo), 0, 1)
gr = g / np.maximum(r, 1e-3)
m = s(r, 0.15, 0.3) * s(gr, 0.5, 0.62) * (1 - s(gr, 0.95, 1.05)) * (1 - s(b / np.maximum(g, 1e-3), 0.7, 0.85))
im = Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.5))
im.save(sys.argv[2]); print("gold share", round(float((np.asarray(im) > 127).mean()), 4))
assert 0 < (np.asarray(im) > 127).mean() < 0.2, "gold mask should be a small share"
