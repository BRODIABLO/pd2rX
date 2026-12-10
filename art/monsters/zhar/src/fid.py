# Face-id rasters per texture set (which LOD0 face each texel belongs to, 1024^2) and face centres, for 3D-position
# masks in calib_zhar.py. General for any refine/body.npz + refine/sets.json. py -3 src/fid.py
import os
import numpy as np, json
from PIL import Image, ImageDraw
W = os.environ["ZHAR_RUN"]
d = np.load(W + "refine/body.npz"); V, F, U = d["verts"], d["faces"], d["uv"]
s = json.load(open(W + "refine/sets.json"))["sets"]
N = 1024
for nm, (a, b) in s.items():
    im = Image.new("RGB", (N, N)); dr = ImageDraw.Draw(im)
    for i in range(a, b):
        j = i - a + 1; dr.polygon([(u * N, (1 - v) * N) for u, v in U[i]], fill=(j & 255, (j >> 8) & 255, (j >> 16) & 255))
    A = np.asarray(im).astype(np.int64); fid = A[..., 0] | (A[..., 1] << 8) | (A[..., 2] << 16)
    np.save(W + f"build/fid_{nm}.npy", (fid - 1 + a).astype(np.int32) * (fid > 0) - (fid == 0))
    print("FID", nm, (fid > 0).mean().round(3))
np.save(W + "build/face_ctr.npy", V[F].mean(1))
