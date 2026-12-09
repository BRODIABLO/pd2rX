"""TripoSG glb (glTF y-up, faces +z) -> body npz in Blender axes (x, -z, y), feet at 0, top at 9.66."""
import sys, numpy as np, trimesh
m = trimesh.load(sys.argv[1], force="mesh")
v = np.asarray(m.vertices, np.float64)
v = np.stack([v[:, 0], -v[:, 2], v[:, 1]], 1)
v[:, 2] -= v[:, 2].min(); v *= 9.66 / v[:, 2].max()
v[:, 0] -= (v[:, 0].max() + v[:, 0].min()) / 2
c = v[(abs(v[:, 2] - 6) < 0.05) & (abs(v[:, 0]) < 0.4)]
v[:, 1] += 0.15 - (c[:, 1].min() + c[:, 1].max()) / 2  # chest centre on the rig's spine line
np.savez(sys.argv[2], verts=v.astype(np.float32), faces=np.asarray(m.faces, np.int32))
print(v.min(0).round(2), v.max(0).round(2))
