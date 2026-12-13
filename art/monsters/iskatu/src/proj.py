"""Project the owner's reference paintings onto LOD0's texture: each texel takes the colour of every reference view that
sees it (depth test), weighted by how squarely it faces that view. Red scars are painted out of the references first
(the design keeps scars as symbols only); the symbol scars are drawn on afterwards. Texels no view sees keep the
procedural albedo.

  py -3 proj.py proj.npz views.json procedural_albedo.png symbols.png out.png [mask.png]

mask.png (tex_bl.py's baked part masks): claws, fangs and eyes keep the procedural ivory and glow, since a small
misregistration of the paintings darkens them.
"""
import json
import os
import sys

import cv2
import numpy as np
from PIL import Image

P = np.load(sys.argv[1]); V = json.load(open(sys.argv[2]))
HERE = os.path.dirname(os.path.abspath(sys.argv[2]))          # reference and mask paths are relative to views.json
for _v in V.values():
    _v["file"], _v["mask"] = (os.path.join(HERE, _v[k]) for k in ("file", "mask"))
proc = np.asarray(Image.open(sys.argv[3]).convert("RGB")).astype(np.float32) / 255
sym = np.asarray(Image.open(sys.argv[4]).convert("L")).astype(np.float32) / 255
out = sys.argv[5]
S = proc.shape[0]
pos, nrm, cov = P["pos"][::-1], P["nrm"][::-1], P["cov"][::-1]     # Blender pixel rows run bottom-up
nrm = nrm / np.maximum(np.linalg.norm(nrm, axis=2, keepdims=True), 1e-6)
acc = np.zeros((S, S, 3), np.float32); wsum = np.zeros((S, S), np.float32)


def load_ref(v):
    im = cv2.cvtColor(cv2.imread(v["file"], cv2.IMREAD_COLOR), cv2.COLOR_BGR2RGB)
    if v.get("flip"):
        im = im[:, ::-1].copy()
    f = im.astype(np.int16)
    bg = np.median(np.concatenate([f[:8, :8].reshape(-1, 3), f[:8, -8:].reshape(-1, 3)]), 0)
    mask = np.linalg.norm(f - bg, axis=2) > 14
    if "mask" in v:  # cleaned silhouette (the front sheet's cast-pose inset removed)
        mask = np.load(v["mask"])[:, ::-1] if v.get("flip") else np.load(v["mask"])
    hsv = cv2.cvtColor(im, cv2.COLOR_RGB2HSV).astype(np.int16)  # red marks (slashes and glyphs), not rope or ivory
    scar = ((hsv[..., 0] < 9) | (hsv[..., 0] > 160)) & (hsv[..., 1] > 70) & (hsv[..., 2] > 50)
    scar = cv2.dilate(scar.astype(np.uint8), np.ones((7, 7), np.uint8))
    im = cv2.inpaint(im, scar, 6, cv2.INPAINT_TELEA)
    return im.astype(np.float32) / 255, mask


def best_shift(depth, mask, r=40):
    """Pixel shift (dx, dy) of the reference that best overlays the model's silhouette on the painting."""
    a = np.isfinite(depth)[::2, ::2].astype(np.float32); b = mask[::2, ::2].astype(np.float32)
    best, arg = -1, (0, 0)
    for dy in range(-r // 2, r // 2 + 1, 2):
        for dx in range(-r // 2, r // 2 + 1, 2):
            s = (np.roll(np.roll(a, dy, 0), dx, 1) * b).sum() / (a.sum() + b.sum())
            if s > best:
                best, arg = s, (dx * 2, dy * 2)
    return arg, 2 * best


for name, v in V.items():
    d, r = np.array(v["dir"], float), np.array(v["right"], float)
    up = np.cross(r, d)
    D = P["depth_" + name]
    ref, mask = load_ref(v)
    (sx, sy), iou = best_shift(D, mask)
    print(name, "shift", sx, sy, "overlap %.3f" % iou)
    px = v["cx"] + (pos @ r) * v["ppu"]
    py = v["feet"] - (pos @ up) * v["ppu"]
    ix = np.clip(np.round(px).astype(int), 0, v["w"] - 1); iy = np.clip(np.round(py).astype(int), 0, v["h"] - 1)
    td = pos @ d
    vis = cov & (td - D[iy, ix] < 0.05) & mask[np.clip(iy + sy, 0, v["h"] - 1), np.clip(ix + sx, 0, v["w"] - 1)]
    w = np.clip(-(nrm @ d), 0, 1) ** 2 * vis
    col = cv2.remap(ref, (px + sx).astype(np.float32), (py + sy).astype(np.float32), cv2.INTER_LINEAR,
                    borderMode=cv2.BORDER_REPLICATE)
    acc += col * w[..., None]; wsum += w
proj = acc / np.maximum(wsum, 1e-6)[..., None]
t = np.clip(wsum / 0.15, 0, 1)[..., None]
alb = proj * t + proc * (1 - t)
if len(sys.argv) > 6:
    mk = np.asarray(Image.open(sys.argv[6]).convert("RGB")).astype(np.float32) / 255
    keep = np.clip(np.maximum(mk[..., 1], 0.5 * mk[..., 0]), 0, 1)[..., None]
    alb = alb * (1 - keep) + proc * keep
# symbol scars: front projection, front-facing surfaces
u = (pos[..., 0] + 3.2) / 6.4 * sym.shape[1]; vv = (8.0 - pos[..., 2]) / 4.2 * sym.shape[0]
s = cv2.remap(sym, u.astype(np.float32), vv.astype(np.float32), cv2.INTER_LINEAR, borderValue=0)
s *= np.clip((-nrm[..., 1] - 0.2) / 0.3, 0, 1) * cov
ember = np.array([0.42, 0.06, 0.03], np.float32)       # carved: dark red groove, not paint
s = 0.85 * s[..., None]
alb = alb * (1 - s) + np.minimum(alb, ember) * s * 0.4 + ember * s * 0.6
# fill outside the islands (texture filtering at UV seams)
img = (np.clip(alb, 0, 1) * 255).astype(np.uint8)
hole = (~cov).astype(np.uint8)
img = cv2.inpaint(img, hole, 3, cv2.INPAINT_TELEA) if hole.any() else img
Image.fromarray(img).save(out)
print("albedo", out, "projected %.0f%% of texels" % (100 * (wsum[cov] > 0.02).mean()))
