# The game mesh in the runner's refine formats: refine/body.npz (verts, faces, uv per face corner), mesh.npz (verts, faces),
# refine/body_high.npz (the grafted high-poly); body faces first, then head (texture set 1 starts at face TB).
# Lucion only. blender -b build/stage1.blend -P export_npz_bl.py
import bpy, numpy as np, json, os
W = os.environ["LUCION_RUN"].rstrip("/") + "/"
def arr(o, uv=False):
    me = o.data; M = o.matrix_world
    V = np.array([(M @ v.co)[:] for v in me.vertices], np.float32)
    F = np.array([p.vertices[:] for p in me.polygons], np.int64)
    if not uv: return V, F
    U = np.empty(len(me.loops) * 2, np.float32); me.uv_layers.active.data.foreach_get("uv", U)
    return V, F, U.reshape(-1, 3, 2)
vb, fb, ub = arr(bpy.data.objects["lo_body"], True); vh, fh, uh = arr(bpy.data.objects["lo_head"], True)
V = np.concatenate([vb, vh]); F = np.concatenate([fb, fh + len(vb)]); U = np.concatenate([ub, uh])
np.savez(W + "refine/body.npz", verts=V, faces=F, uv=U); np.savez(W + "mesh.npz", verts=V, faces=F)
hb, gb = arr(bpy.data.objects["hi"]); hh, gh = arr(bpy.data.objects["hi_head"])
np.savez(W + "refine/body_high.npz", verts=np.concatenate([hb, hh]), faces=np.concatenate([gb, gh + len(hb)]))
json.dump({"body_faces": len(fb), "head_faces": len(fh), "verts": len(V), "z": [float(V[:, 2].min()), float(V[:, 2].max())]},
          open(W + "refine/sets.json", "w"))
print("NPZ", len(V), len(F), "head from face", len(fb))
