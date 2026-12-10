# Lucion only: wing and side-tail polylines (x, z read off rig/grid_front.png; y taken from the mesh there), and the
# vertex labels they claim (nearest polyline, body chains from refine.json competing). Writes rig/extra_parts.json and
# rig/labels.png (front | side | back, colour per label). py extra_parts.py
import json, os, numpy as np
from PIL import Image, ImageDraw
W = os.environ["LUCION_RUN"].rstrip("/") + "/"
V = np.load(W + "mesh.npz")["verts"].astype(float)
J = json.load(open(W + "refine.json"))["joints"]

def y_at(x, z, r=0.3, q=50):
    m = (np.abs(V[:, 0] - x) < r) & (np.abs(V[:, 2] - z) < r)
    return float(np.percentile(V[m, 1], q)) if m.any() else -1.0

def poly(xz, q=50):
    return [[x, y_at(x, z, q=q), z] for x, z in xz]

# left side (+x); right is the mirror
WING_ROOT = [(0.8, 9.6), (1.7, 9.9), (3.15, 10.7)]                       # clavicle, shoulder -> elbow (wing knuckle)
DIGITS = {"index": [(3.15, 10.7), (3.25, 8.5), (3.3, 6.4)],               # inner digit
          "middle": [(3.15, 10.7), (4.1, 8.0), (4.85, 5.5), (4.6, 3.8)],
          "ring": [(3.15, 10.7), (4.8, 9.6), (5.9, 7.9), (6.1, 7.0)]}
# the strip from the hip to (2.0, 4.4) is fused to the thigh in the mesh: it stays on the body, the chain starts below
SIDE_TAIL = [(2.0, 4.4), (3.0, 3.0), (4.35, 2.2), (4.5, 1.6), (3.7, 1.3), (2.7, 1.35)]
L = {"wing_L": poly(WING_ROOT, q=95)}            # the wing root sits on the back, behind the shoulder blade
for k, v in DIGITS.items():
    L["wing_L_" + k] = poly(v)
L["stail_L"] = poly(SIDE_TAIL)
for k in list(L):
    L[k.replace("_L", "_R")] = [[-x, y, z] for x, y, z in L[k]]   # mirrored: the mesh is near-symmetric

def seg_dist(P, pts):
    pts = np.asarray(pts); d = np.full(len(P), 1e9)
    for a, b in zip(pts[:-1], pts[1:]):
        ab = b - a; t = np.clip(((P - a) @ ab) / (ab @ ab), 0, 1)
        d = np.minimum(d, np.linalg.norm(P - (a + t[:, None] * ab), axis=1))
    return d

names = list(J) + list(L)
D = np.stack([seg_dist(V, J[n] if n in J else L[n]) for n in names], 1)
for i, n in enumerate(names):   # an arm owns only its own thickness: the membrane behind it is wing
    cap = 0.45 if n.startswith("arm_") else 0.4 if n in ("wing_L", "wing_R") else 0.9 if n.startswith("wing")         else 0.5 if n.startswith("stail") else None   # each extra part owns only its reach; the rest stays body
    if cap:
        D[:, i] += np.where(D[:, i] > cap, 5.0, 0.0)
    if n in ("wing_L", "wing_R"):   # the root claims only what sits behind it (the back), never the chest
        D[:, i] += np.where(V[:, 1] < min(p[1] for p in L[n]) - 0.15, 5.0, 0.0)
lab = D.argmin(1)
json.dump({"polylines": L, "labels": {n: np.flatnonzero(lab == i).tolist() for i, n in enumerate(names) if n in L}},
          open(W + "rig/extra_parts.json", "w"))
for i, n in enumerate(names):
    print(n, int((lab == i).sum()))

col = {}
rng = np.random.default_rng(3)
for i, n in enumerate(names):
    col[i] = (90, 90, 90) if n in J else tuple(int(c) for c in rng.integers(80, 255, 3))
S, H = 40, 14
def panel(ix, sgn, depth):
    w = int(14 * S); im = Image.new("RGB", (w, H * S), (18, 18, 20)); dr = ImageDraw.Draw(im)
    o = np.argsort(sgn * V[:, depth])
    for k in o:
        dr.point((w / 2 + sgn * V[k, ix] * S, H * S - (V[k, 2] + 0.5) * S), fill=col[lab[k]])
    for n, pts in L.items():
        p = [(w / 2 + sgn * x[ix] * S, H * S - (x[2] + 0.5) * S) for x in pts]
        dr.line(p, fill=(255, 255, 0)); [dr.ellipse((a - 2, b - 2, a + 2, b + 2), fill=(255, 0, 0)) for a, b in p]
    return im
ims = [panel(0, 1, 1), panel(1, 1, 0), panel(0, -1, 1)]   # front (+x right), side (y right), back
out = Image.new("RGB", (sum(i.width for i in ims), H * S)); x = 0
for i in ims:
    out.paste(i, (x, 0)); x += i.width
out.save(W + "rig/labels.png")
