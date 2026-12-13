"""Place a TripoSG head (made from a crop of the side reference, snout toward -x) in body space: its profile box is
mapped onto the crop's silhouette box in the side reference (101.3 px/unit, y = (px - 560) / ppu,
z = (994 - py) / ppu), and its width is scaled to the front reference's head width at eye height.

  py -3 headfit.py head.npz head_rgba.png crop_x0 crop_y0 front_mask.npy out.npz [body.npz]
"""
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

z = np.load(sys.argv[1]); v = z["verts"].astype(float)
v = np.stack([-v[:, 1], v[:, 0], v[:, 2]], 1)                       # quarter turn: snout -x -> -y
a = np.asarray(Image.open(sys.argv[2]))[..., 3] > 128
x0, y0 = int(sys.argv[3]), int(sys.argv[4])
ys, xs = np.where(a)
PPU, CX, FEET = 101.3, 560, 994
wy0, wy1 = (xs.min() + x0 - CX) / PPU, (xs.max() + x0 - CX) / PPU
wz0, wz1 = (FEET - (ys.max() + y0)) / PPU, (FEET - (ys.min() + y0)) / PPU
sy = (wy1 - wy0) / (v[:, 1].max() - v[:, 1].min())
sz = (wz1 - wz0) / (v[:, 2].max() - v[:, 2].min())
out = np.empty_like(v)
out[:, 1] = wy0 + (v[:, 1] - v[:, 1].min()) * sy
out[:, 2] = wz0 + (v[:, 2] - v[:, 2].min()) * sz
out[:, 0] = v[:, 0] * (sy + sz) / 2
# width: front reference silhouette at eye height (front: 140.8 px/unit, centre 478, feet 1371)
EYE = 8.45
fm = np.load(sys.argv[5])
row = fm[int(round(1371 - EYE * 140.8))]
cols = np.where(row)[0]; cols = cols[np.abs(cols - 478) < 140]                 # the head, not the raised spikes
ref_w = (cols.max() - cols.min()) / 140.8
band = out[np.abs(out[:, 2] - EYE) < 0.03]
band = band[band[:, 1] < 0.3]                                                    # face and skull, not the crest behind
mesh_w = band[:, 0].max() - band[:, 0].min()
kx = ref_w / mesh_w
out[:, 0] *= kx
# neck: below the jaw the crop's head mesh flares into a shoulder plate. Morph it onto the body's neck: per height and
# angle around the neck axis, scale the radius to the body's outline (full below MORPH_FULL, none above MORPH_END),
# so where the graft cuts both, the two surfaces coincide.
body = np.load(sys.argv[7])["verts"] if len(sys.argv) > 7 else None
MORPH_FULL, MORPH_END, AXIS_Y, NA, DZ, BODY_TOP = 7.75, 8.05, 0.1, 72, 0.04, 7.66
if body is not None:
    def polar(v):
        th = np.arctan2(v[:, 1] - AXIS_Y, v[:, 0]); r = np.hypot(v[:, 0], v[:, 1] - AXIS_Y)
        return ((th + np.pi) / (2 * np.pi) * NA).astype(int) % NA, r
    zs = np.arange(7.2, MORPH_END + DZ, DZ)

    def outline(v, xmax):
        """max radius per (height bin, angle bin), gaps filled from the neighbouring angles"""
        R = np.zeros((len(zs), NA))
        for i, zz in enumerate(zs):
            s = v[(np.abs(v[:, 2] - zz) < DZ / 2) & (np.abs(v[:, 0]) < xmax)]
            if len(s):
                k, r = polar(s); np.maximum.at(R[i], k, r)
            for _ in range(NA):
                if (R[i] > 0).all() or not (R[i] > 0).any():
                    break
                R[i] = np.where(R[i] > 0, R[i], np.maximum(np.roll(R[i], 1), np.roll(R[i], -1)))
        return R
    Rb, Rh = outline(body, 1.3), outline(out, 3.0)
    top = np.argmin(abs(zs - BODY_TOP))
    Rb[top:] = Rb[top]                      # above the cut the body is its old head: hold the neck outline there
    Rb *= 0.97                              # just inside the body, so the head piece leaves no lip where it is cut
    ratio = np.where((Rb > 0) & (Rh > 0), Rb / np.maximum(Rh, 1e-6), 1.0)
    ratio = ndimage.gaussian_filter(ratio, (1.0, 1.5), mode=("nearest", "wrap"))
    sel = out[:, 2] < MORPH_END
    p = out[sel]
    th = np.arctan2(p[:, 1] - AXIS_Y, p[:, 0])
    ai = (th + np.pi) / (2 * np.pi) * NA - 0.5
    zi = (p[:, 2] - zs[0]) / DZ             # bilinear in height and angle, so no terraces
    rr = ndimage.map_coordinates(np.concatenate([ratio, ratio[:, :1]], 1), [zi, np.mod(ai, NA)], order=1, mode="nearest")
    w = np.clip((MORPH_END - p[:, 2]) / (MORPH_END - MORPH_FULL), 0, 1); w = w * w * (3 - 2 * w)
    f = 1 - w + w * rr
    out[sel, 0] = p[:, 0] * f
    out[sel, 1] = AXIS_Y + (p[:, 1] - AXIS_Y) * f
    print("neck morph: radius ratio at z 7.6 min %.2f max %.2f" % (ratio[np.argmin(abs(zs - 7.6))].min(), ratio[np.argmin(abs(zs - 7.6))].max()))
np.savez(sys.argv[6], verts=out.astype(np.float32), faces=z["faces"])
print("head scale y %.3f z %.3f, width %.2f -> %.2f (x %.2f), box y %.2f..%.2f z %.2f..%.2f" % (
    sy, sz, mesh_w, ref_w, kx, wy0, wy1, wz0, wz1))
