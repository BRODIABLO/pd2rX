# The game mesh in the runner's refine formats: refine/body.npz (verts, faces, uv per face corner), mesh.npz (verts,
# faces), refine/body_high.npz (the assembled highs); faces in set order body, head, staff (refine/sets.json ranges).
# Zhar only (3 sets); adapted from art/monsters/lucion/src/export_npz_bl.py. blender -b build/stage1.blend -P export_npz_bl.py
import os
import bpy, numpy as np, json
W = os.environ["ZHAR_RUN"]
def arr(o, uv=False):
    me = o.data; M = o.matrix_world
    V = np.array([(M @ v.co)[:] for v in me.vertices], np.float32)
    me.calc_loop_triangles()
    if not uv:
        return V, np.array([t.vertices[:] for t in me.loop_triangles], np.int64)
    F = np.array([p.vertices[:] for p in me.polygons], np.int64)
    U = np.empty(len(me.loops) * 2, np.float32); me.uv_layers.active.data.foreach_get("uv", U)
    return V, F, U.reshape(-1, 3, 2)
V, F, U, sets, n = [], [], [], {}, 0
fig = 0
for nm in ("body", "head", "staff"):
    v, f, u = arr(bpy.data.objects["lo_" + nm], True)
    sets[nm] = [sum(len(x) for x in F), sum(len(x) for x in F) + len(f)]
    V.append(v); F.append(f + n); U.append(u); n += len(v)
    fig = n if nm == "head" else fig
V, F, U = np.concatenate(V), np.concatenate(F), np.concatenate(U)
np.savez(W + "refine/body.npz", verts=V, faces=F, uv=U); np.savez(W + "mesh.npz", verts=V, faces=F)
HV, HF, n = [], [], 0
for nm in ("hi", "hi_head", "hi_staff"):
    v, f = arr(bpy.data.objects[nm]); HV.append(v); HF.append(f + n); n += len(v)
np.savez(W + "refine/body_high.npz", verts=np.concatenate(HV), faces=np.concatenate(HF))
json.dump({"sets": sets, "figure_verts": fig, "verts": len(V), "z": [float(V[:, 2].min()), float(V[:, 2].max())]}, open(W + "refine/sets.json", "w"))
print("NPZ", len(V), len(F), sets)
