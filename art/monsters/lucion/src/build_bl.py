# Lucion stage 2-3: graft the head close-up onto the TRELLIS.2 body, cut the body's own head, neck and gorget, then
# closed game meshes (solidify + voxel skin, weld, crumbs out, decimate) with xatlas UVs, scaled to the unit's height.
# Lucion only (cut regions, budgets); adapted from examples/monster_author/leoric/remake/build1_bl.py.
"""blender -b -P build_bl.py -- out.blend   (env DZ: head lift, default 0.025)"""
import os, sys, math, subprocess, json
import bpy, bmesh, numpy as np
from mathutils import Matrix, Vector

A = sys.argv[sys.argv.index("--") + 1:]
OUT = os.path.abspath(A[0])
W = os.environ["LUCION_RUN"].rstrip("/") + "/"
DZ = float(os.environ.get("DZ", "0.025"))
TB, TH = 30000, 10000                      # body (wings, tails) and head (horn crown, gorget) triangle budgets
VOX = {"lo_body": 0.0016, "lo_head": 0.0010}
MINPART = 300
HEIGHT = 13.0                              # floor to tallest horn tip, Blender units (Diablo's rig: head ~12.3)
NECK = Vector((0.0, -0.13))                # the neck axis (x, y) in the generator frame, from the slice profile
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
report = {}


def imp(f):
    before = set(sc.objects)
    bpy.ops.import_scene.gltf(filepath=W + "image3d/" + f)
    ms = [o for o in set(sc.objects) - before if o.type == "MESH"]
    assert len(ms) == 1, (f, len(ms))
    o = ms[0]
    bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return o


def cut(o, test):
    bm = bmesh.new(); bm.from_mesh(o.data)
    kill = [f for f in bm.faces if test(f.calc_center_median())]
    bmesh.ops.delete(bm, geom=kill, context="FACES")
    bm.to_mesh(o.data); bm.free()
    return len(kill)


def r_neck(co):
    return math.hypot(co.x - NECK.x, co.y - NECK.y)


hi = imp("body.tex.glb"); hi.name = "hi"
# the body's own head with its horns, neck and gorget: the head close-up brings the only head and gorget
report["body_cut"] = cut(hi, lambda co: (co.z > 0.355 and r_neck(co) < 0.16) or (0.30 < co.z <= 0.355 and r_neck(co) < 0.075))
hh = imp("head.tex.glb"); hh.name = "hi_head"
x = np.load(W + "image3d/head_xf.npz"); s, R, t = float(x["s"]), x["R"], x["t"] + np.array([0, 0, DZ])
hh.matrix_world = Matrix([[*(s * R[i]), t[i]] for i in range(3)] + [[0, 0, 0, 1]])
bpy.ops.object.select_all(action="DESELECT"); hh.select_set(True); bpy.context.view_layer.objects.active = hh
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
# the close-up's own shoulders and chest spikes below the gorget: the body keeps its own
report["head_cut"] = cut(hh, lambda co: co.z < 0.315 and abs(co.x) > 0.068)


def low(src, name, n):
    o = src.copy(); o.data = src.data.copy(); o.name = name; sc.collection.objects.link(o)
    o.data.materials.clear()
    bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o
    so = o.modifiers.new("so", "SOLIDIFY"); so.thickness = VOX[name] * 1.6; so.offset = 0.0; so.use_even_offset = False
    bpy.ops.object.modifier_apply(modifier="so")
    rm = o.modifiers.new("rm", "REMESH"); rm.mode = "VOXEL"; rm.voxel_size = VOX[name]; rm.adaptivity = 0.0
    bpy.ops.object.modifier_apply(modifier="rm")
    bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=2e-5)
    bm.verts.ensure_lookup_table()
    seen, small, sizes = set(), [], []
    for v0 in bm.verts:
        if v0.index in seen:
            continue
        comp, stack = [], [v0]; seen.add(v0.index)
        while stack:
            v = stack.pop(); comp.append(v)
            for e in v.link_edges:
                w = e.other_vert(v)
                if w.index not in seen:
                    seen.add(w.index); stack.append(w)
        if len(comp) < MINPART:
            small += comp; sizes.append(len(comp))
    bmesh.ops.delete(bm, geom=small, context="VERTS")
    bm.to_mesh(o.data); bm.free()
    report[name + "_crumbs"] = {"islands": len(sizes), "verts": len(small), "largest": max(sizes, default=0)}
    for _ in range(4):
        if len(o.data.polygons) <= n * 1.05:
            break
        d = o.modifiers.new("dec", "DECIMATE"); d.ratio = n / len(o.data.polygons); d.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier="dec")
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.mesh.quads_convert_to_tris()
    bpy.ops.object.mode_set(mode="OBJECT")
    report[name] = {"tris": len(o.data.polygons), "verts": len(o.data.vertices)}
    return o


lo = low(hi, "lo_body", TB); lh = low(hh, "lo_head", TH)
# unit frame: floor at z 0, tallest point at HEIGHT
objs = [hi, hh, lo, lh]
zmin = min(min((o.matrix_world @ v.co).z for v in o.data.vertices) for o in (lo, lh))
zmax = max(max((o.matrix_world @ v.co).z for v in o.data.vertices) for o in (lo, lh))
k = HEIGHT / (zmax - zmin)
S = Matrix.Translation((0, 0, -zmin * k)) @ Matrix.Scale(k, 4)
for o in objs:
    o.matrix_world = S @ o.matrix_world
    bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
report["scale"] = k; report["gen_z"] = [zmin, zmax]
os.makedirs(W + "build", exist_ok=True)
for o, nm in ((lo, "body"), (lh, "head")):
    me = o.data
    V = np.array([v.co[:] for v in me.vertices], np.float32); F = np.array([p.vertices[:] for p in me.polygons], np.int64)
    np.savez(W + "build/%s_lo.npz" % nm, v=V, f=F)
    r = subprocess.run([os.environ.get("HUNYUAN_PY", "python"), W + "src/xatlas_run.py",
                        W + "build/%s_lo.npz" % nm, W + "build/%s_uv.npz" % nm, "2048"], capture_output=True, text=True)
    print(r.stdout.strip(), r.stderr[-300:])
    UV = np.load(W + "build/%s_uv.npz" % nm)["uv"].reshape(-1, 2)
    while me.uv_layers:
        me.uv_layers.remove(me.uv_layers[0])
    me.uv_layers.new(name="UVMap"); me.uv_layers.active.data.foreach_set("uv", UV.ravel())
    mt = bpy.data.materials.new("lucion_" + nm); mt.use_nodes = True; me.materials.append(mt)
    bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.shade_smooth()
json.dump(report, open(W + "build/report.json", "w"), indent=1)
print("BUILD", json.dumps(report))
bpy.ops.wm.save_as_mainfile(filepath=OUT)
