"""Blender: rig.blend + joints.json + TripoSG body npz -> master.blend (fitted rig, symmetric high body, skinned LOD0).

  blender -b rig.blend -noaudio --python build_ai_bl.py -- joints.json body.npz master.blend [--tris 40000]

The high body (symmetrised, collection "HIGH", hidden) is the bake source; LOD0 is decimated from it and weighted by
bone heat to the fitted bones only (every other donor bone keeps no weight).
"""
import json
import sys

import bpy
import numpy as np
from mathutils import Vector

a = sys.argv[sys.argv.index("--") + 1:]
joints, body_path, out = a[:3]
TRIS = int(a[a.index("--tris") + 1]) if "--tris" in a else 40000
rig = bpy.data.objects["rig"]
J = json.load(open(joints))

# 1. fit the rig; keep each bone's roll as close to the donor's as the new direction allows
bpy.context.view_layer.objects.active = rig
bpy.ops.object.mode_set(mode="EDIT")
eb = rig.data.edit_bones
for n, (h, t) in J.items():
    b = eb.get(n)
    if b is None:
        raise SystemExit("rig has no bone %s" % n)
    z = b.z_axis.copy()
    b.use_connect = False
    b.head, b.tail = Vector(h), Vector(t)
    b.align_roll(z)
bpy.ops.object.mode_set(mode="OBJECT")

# 2. high body: weld, mirror the character's left (+x) onto the right
z = np.load(body_path)
me = bpy.data.meshes.new("body_high")
me.from_pydata(z["verts"].tolist(), [], z["faces"].tolist())
me.update()
hi = bpy.data.objects.new("body_high", me)
high = bpy.data.collections.new("HIGH")
bpy.context.scene.collection.children.link(high)
high.objects.link(hi)
bpy.ops.object.select_all(action="DESELECT")
bpy.context.view_layer.objects.active = hi
hi.select_set(True)
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.mesh.remove_doubles(threshold=1e-4)
bpy.ops.mesh.symmetrize(direction="POSITIVE_X", threshold=2e-3)
bpy.ops.object.mode_set(mode="OBJECT")
bpy.ops.object.shade_smooth()

# 3. LOD0: decimated copy
lo = hi.copy(); lo.data = hi.data.copy(); lo.name = lo.data.name = "iskatu"
bpy.data.collections["LOD0"].objects.link(lo)
bpy.ops.object.select_all(action="DESELECT")
bpy.context.view_layer.objects.active = lo
lo.select_set(True)
dec = lo.modifiers.new("dec", "DECIMATE")
dec.ratio = min(1.0, TRIS / len(lo.data.polygons)); dec.use_symmetry = True; dec.symmetry_axis = "X"
bpy.ops.object.modifier_apply(modifier="dec")
bpy.ops.object.shade_smooth()

# 4. bone heat to the fitted bones only
keep = {b.name: b.use_deform for b in rig.data.bones}
for b in rig.data.bones:
    b.use_deform = b.name in J
rig.select_set(True)
bpy.context.view_layer.objects.active = rig
bpy.ops.object.parent_set(type="ARMATURE_AUTO")
for b in rig.data.bones:
    b.use_deform = keep[b.name]
bare = [v.index for v in lo.data.vertices if not any(g.weight > 1e-4 for g in v.groups)]
unweighted = len(bare)
if bare:  # bone heat skips some small islands: give each the weights of the nearest weighted vertex
    from mathutils.kdtree import KDTree
    vs = lo.data.vertices; sbare = set(bare)
    kd = KDTree(len(vs) - len(bare))
    for v in vs:
        if v.index not in sbare:
            kd.insert(v.co, v.index)
    kd.balance()
    for i in bare:
        src = vs[kd.find(vs[i].co)[1]]
        for g in src.groups:
            lo.vertex_groups[g.group].add([i], g.weight, "REPLACE")

# 5. one UV atlas
bpy.ops.object.select_all(action="DESELECT")
bpy.context.view_layer.objects.active = lo
lo.select_set(True)
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=1.15, island_margin=0.003, area_weight=0.0, scale_to_bounds=True)
bpy.ops.uv.pack_islands(margin=0.003, rotate=True)
bpy.ops.object.mode_set(mode="OBJECT")
high.hide_render = True
hi.hide_set(True)
print("BUILD high faces %d, LOD0 tris %d, unweighted verts %d" % (
    len(hi.data.polygons), sum(len(p.vertices) - 2 for p in lo.data.polygons), unweighted))
bpy.ops.wm.save_as_mainfile(filepath=out)
