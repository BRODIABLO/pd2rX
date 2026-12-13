# Concept projection for the body set (texproj.project with Zhar's own texel rasters): exact per-texel rest positions and
# normals by barycentric interpolation in the set's UVs (texture sets overlap in UV, so texture_bl prep cannot be used),
# then the staff-free front (image3d/body_rgba.png, the generator's own input) and back.png (staff columns masked out).
# Writes build/pos_<set>.npz (pos, cov at 2048) for every set, build/proj_body.npz (col (N,N,3) 0..1, w (N,N)) and build/proj_body.json. Zhar only. py -3 src/proj_zhar.py
import os
import json, sys, numpy as np
from PIL import Image, ImageDraw
from assetkit.monster3d import texproj as tp

W = os.environ["ZHAR_RUN"]
N = 2048
d = np.load(W + "refine/body.npz"); V, F, U = d["verts"].astype(np.float64), d["faces"], d["uv"].astype(np.float64)
SETS = json.load(open(W + "refine/sets.json"))["sets"]
# vertex normals (area weighted)
fn = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
VN = np.zeros_like(V)
for k in range(3):
    np.add.at(VN, F[:, k], fn)
VN /= np.maximum(np.linalg.norm(VN, axis=1, keepdims=True), 1e-12)


def raster(a, b):
    """Exact rest position and normal per texel of the set with faces [a, b), by barycentric interpolation in its UVs."""
    im = Image.new("RGB", (N, N)); dr = ImageDraw.Draw(im)
    for i in range(a, b):
        j = i - a + 1; dr.polygon([(u * N, (1 - v) * N) for u, v in U[i]], fill=(j & 255, (j >> 8) & 255, (j >> 16) & 255))
    A = np.asarray(im).astype(np.int64); fid = (A[..., 0] | (A[..., 1] << 8) | (A[..., 2] << 16)) - 1 + a
    cov = fid >= a
    yy, xx = np.nonzero(cov); fi = fid[yy, xx]
    p = np.stack([(xx + 0.5) / N, 1 - (yy + 0.5) / N], 1)
    t = U[fi]
    v0, v1, v2 = t[:, 1] - t[:, 0], t[:, 2] - t[:, 0], p - t[:, 0]
    d00, d01, d11 = (v0 * v0).sum(1), (v0 * v1).sum(1), (v1 * v1).sum(1)
    d20, d21 = (v2 * v0).sum(1), (v2 * v1).sum(1)
    den = d00 * d11 - d01 * d01; den = np.where(np.abs(den) < 1e-18, 1e-18, den)
    bv = (d11 * d20 - d01 * d21) / den; bw = (d00 * d21 - d01 * d20) / den
    bc = np.clip(np.stack([1 - bv - bw, bv, bw], 1), 0, 1); bc /= bc.sum(1, keepdims=True)
    pos = np.zeros((N, N, 3), np.float32); nrm = np.zeros((N, N, 3), np.float32)
    pos[yy, xx] = (V[F[fi]] * bc[..., None]).sum(1); nrm[yy, xx] = (VN[F[fi]] * bc[..., None]).sum(1)
    return pos, nrm, cov


for nm, (a_, b_) in SETS.items():
    P_, N_, C_ = raster(a_, b_)
    np.savez_compressed(W + "build/pos_%s.npz" % nm, pos=P_, cov=C_)
    if nm == "body":
        pos, nrm, cov = P_, N_, C_
# views: front = generator input (alpha mask), back = concept back with the staff (image right side) masked out
fr = np.asarray(Image.open(W + "image3d/body_rgba.png").convert("RGBA"))
bk = np.asarray(Image.open(W + "concept/back.png").convert("RGB")); bm = tp.sheet_mask(bk); bm[:, 690:] = False
views = [{"name": "front", "dir": "front", "image": (fr[..., :3].copy(), fr[..., 3] > 128), "part": {"x": [-1.32, 5]}, "warp": 0.05},
         {"name": "back", "dir": "back", "image": (bk, bm), "part": {"x": [-1.32, 5]}, "warp": 0.08}]
prep = {"pos": pos, "nrm": nrm, "cov": cov, "verts": V, "tris": F[:SETS["staff"][0]]}     # figure only: the staff is not in the sheets
col, w, rep = tp.project(prep, views, min_overlap=0.80, warp=0.05)
np.savez_compressed(W + "build/proj_body.npz", col=col.astype(np.float16), w=w.astype(np.float16))
json.dump(rep, open(W + "build/proj_body.json", "w"), indent=1, default=float)
print("PROJ", json.dumps([{k: r.get(k) for k in ("view", "overlap", "iou", "used", "visible")} for r in rep], default=float))
