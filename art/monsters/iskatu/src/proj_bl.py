"""Blender: master.blend -> what the reference projection needs (proj.npz): LOD0's surface position and normal per
texel (baked on its UVs) and a depth map per reference view (ray cast through every reference pixel).

  blender -b master.blend -noaudio --python proj_bl.py -- views.json out.npz [--size 2048]

views.json: {name: {"w", "h", "ppu", "cx", "feet", "dir": [x, y, z] (view direction), "right": [x, y, z],
"flip": bool}}; a reference pixel (px, py) sees the world point right * (px - cx) / ppu + up * (feet - py) / ppu.
"""
import json
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

a = sys.argv[sys.argv.index("--") + 1:]
V = json.load(open(a[0])); out = a[1]
SIZE = int(a[a.index("--size") + 1]) if "--size" in a else 2048
sc = bpy.context.scene
lo = bpy.data.objects["iskatu"]
rig = bpy.data.objects["rig"]
if rig.animation_data:
    rig.animation_data.action = None
for pb in rig.pose.bones:
    pb.matrix_basis.identity()
bpy.context.view_layer.update()

# 1. bake position and normal (object space = rig rest space) on LOD0's UVs
src = lo.data.materials[0]
mat = bpy.data.materials.new("bakepos"); mat.use_nodes = True
N = mat.node_tree.nodes; L = mat.node_tree.links
N.clear()
o = N.new("ShaderNodeOutputMaterial"); em = N.new("ShaderNodeEmission"); L.new(em.outputs[0], o.inputs["Surface"])
geo = N.new("ShaderNodeNewGeometry")
img = N.new("ShaderNodeTexImage")
lo.data.materials[0] = mat
sc.render.engine = "CYCLES"; sc.cycles.samples = 1
bpy.ops.object.select_all(action="DESELECT"); lo.select_set(True); bpy.context.view_layer.objects.active = lo
maps = {}
for name, sock in (("pos", "Position"), ("nrm", "Normal")):
    im = bpy.data.images.new(name, SIZE, SIZE, alpha=True, float_buffer=True); im.colorspace_settings.name = "Non-Color"
    img.image = im; N.active = img
    L.new(geo.outputs[sock], em.inputs["Color"])
    bpy.ops.object.bake(type="EMIT", margin=0)
    px = np.empty(SIZE * SIZE * 4, np.float32); im.pixels.foreach_get(px)
    maps[name] = px.reshape(SIZE, SIZE, 4)
lo.data.materials[0] = src
cov = np.linalg.norm(maps["nrm"][..., :3], axis=2) > 0.5      # texels inside a UV island

# 2. depth per reference pixel (distance along the view direction from a plane 50 units behind the origin)
dg = bpy.context.evaluated_depsgraph_get()
bvh = BVHTree.FromObject(lo, dg)
depth = {}
for name, v in V.items():
    d, r = Vector(v["dir"]).normalized(), Vector(v["right"]).normalized()
    up = r.cross(d)          # right x forward = up
    w, h = v["w"], v["h"]
    D = np.full((h, w), np.inf, np.float32)
    o0 = -50 * d
    for py in range(0, h):
        z = (v["feet"] - py) / v["ppu"]
        for px in range(0, w):
            x = (px - v["cx"]) / v["ppu"]
            hit = bvh.ray_cast(o0 + r * x + up * z, d, 100.0)
            if hit[0] is not None:
                D[py, px] = hit[3] - 50
    depth[name] = D
    print("depth", name, int(np.isfinite(D).sum()), "px hit")
np.savez_compressed(out, pos=maps["pos"][..., :3], nrm=maps["nrm"][..., :3], cov=cov,
                    **{"depth_" + k: d for k, d in depth.items()})
print("PROJ", out)
