"""Drop small loose pieces (remesh specks) from a mesh npz: keep components with at least MIN triangles.
  py -3 islands.py in.npz out.npz [min_tris]"""
import sys
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
z = np.load(sys.argv[1]); v, f = z["verts"], z["faces"]; MIN = int(sys.argv[3]) if len(sys.argv) > 3 else 500
e = np.concatenate([f[:, [0, 1]], f[:, [1, 2]]])
n, lab = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(len(v), len(v))), directed=False)
cnt = np.bincount(lab[f[:, 0]], minlength=n)
keepf = cnt[lab[f[:, 0]]] >= MIN
f = f[keepf]; used = np.unique(f); remap = -np.ones(len(v), np.int64); remap[used] = np.arange(len(used))
np.savez(sys.argv[2], verts=v[used], faces=remap[f].astype(np.int32))
print("islands", n, "kept", int((cnt >= MIN).sum()), "sizes dropped", sorted(cnt[(cnt < MIN) & (cnt > 0)].tolist())[-5:])
