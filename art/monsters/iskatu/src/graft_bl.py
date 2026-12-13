"""Blender: graft the fitted head onto the body.

  blender -b --factory-startup -noaudio --python graft_bl.py -- body.npz head.npz out.npz [--voxel 0.01]

headfit.py has already morphed the head's neck onto the body's neck below z 7.75, so the body is cut flat at BODY_CUT
and the head at HEAD_CUT just below it; both cuts are capped (a voxel remesh needs closed pieces), the pieces overlap in
a thin band where their surfaces coincide, and a voxel remesh fuses them. The band is smoothed so no ring shows.
"""
import sys

import bpy
import numpy as np

a = sys.argv[sys.argv.index("--") + 1:]
VOX = float(a[a.index("--voxel") + 1]) if "--voxel" in a else 0.01
BODY_CUT, HEAD_CUT = 7.7, 7.5      # below headfit's MORPH_FULL: there the head's neck already has the body's shape
SEAM = (7.4, 8.0)
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene


def load(v, f, z_cut, keep_above):
    """Mesh cut by the plane z = z_cut and capped, so the remesh sees a closed volume."""
    me = bpy.data.meshes.new("m"); me.from_pydata(v.astype(np.float64).tolist(), [], f.tolist())
    ob = bpy.data.objects.new("m", me); sc.collection.objects.link(ob)
    bpy.ops.object.select_all(action="DESELECT"); ob.select_set(True); bpy.context.view_layer.objects.active = ob
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.remove_doubles(threshold=1e-5)
    bpy.ops.mesh.bisect(plane_co=(0, 0, z_cut), plane_no=(0, 0, 1), use_fill=True,
                        clear_inner=keep_above, clear_outer=not keep_above)
    bpy.ops.object.mode_set(mode="OBJECT")
    return ob


zb, zh = np.load(a[0]), np.load(a[1])
body = load(zb["verts"], zb["faces"], BODY_CUT, False)
head = load(zh["verts"], zh["faces"], HEAD_CUT, True)
bpy.ops.object.select_all(action="DESELECT")
for o in (body, head):
    o.select_set(True)
bpy.context.view_layer.objects.active = body
bpy.ops.object.join()
bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.mesh.delete_loose(); bpy.ops.object.mode_set(mode="OBJECT")
body.data.remesh_voxel_size = VOX
body.data.use_remesh_fix_poles = False
bpy.ops.object.voxel_remesh()
me = body.data
# smooth the seam band (weights fade in and out at its edges)
vg = body.vertex_groups.new(name="seam")
for vx in me.vertices:
    z = vx.co.z
    if SEAM[0] < z < SEAM[1] and abs(vx.co.x) < 1.2:
        w = min(z - SEAM[0], SEAM[1] - z) / 0.1
        vg.add([vx.index], min(1.0, w), "REPLACE")
sm = body.modifiers.new("seam", "LAPLACIANSMOOTH")
sm.vertex_group = "seam"; sm.iterations = 25; sm.lambda_factor = 0.8; sm.use_volume_preserve = True
bpy.ops.object.modifier_apply(modifier="seam")
n = len(me.vertices)
v = np.empty(n * 3, np.float32); me.vertices.foreach_get("co", v)
me.calc_loop_triangles()
tr = np.empty(len(me.loop_triangles) * 3, np.int32); me.loop_triangles.foreach_get("vertices", tr)
np.savez(a[2], verts=v.reshape(-1, 3), faces=tr.reshape(-1, 3))
print("GRAFT", n, "verts", len(tr) // 3, "tris", "voxel", VOX)
