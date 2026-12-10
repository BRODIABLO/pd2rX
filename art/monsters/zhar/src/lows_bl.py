# Zhar stage 3 (game mesh): closed low-poly per texture set (body, head, staff) from build/assembled.blend: solidify +
# voxel skin, weld, crumbs under MINPART verts removed (listed in build/report.json), decimate to budget, xatlas UVs;
# everything scaled to the unit frame (floor z 0, hood top HEIGHT, staff kept in proportion).
# Zhar only (budgets, voxel sizes); adapted from art/monsters/lucion/src/build_bl.py.
# blender -b build/assembled.blend -P lows_bl.py -- build/stage1.blend
import os, sys, json, subprocess
import bpy, bmesh, numpy as np
from mathutils import Matrix

OUT = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
W = os.environ["ZHAR_RUN"]
PY = os.environ["XATLAS_PYTHON"]   # any Python with xatlas
BUDGET = {"lo_body": 26000, "lo_head": 8000, "lo_staff": 6000}
VOX = {"lo_body": 0.0016, "lo_head": 0.0010, "lo_staff": 0.0009}
SRC = {"lo_body": "hi", "lo_head": "hi_head", "lo_staff": "hi_staff"}
MINPART = 300
HEIGHT = 7.0       # floor to hood top, Blender units (summoner: head joint 6.36, headdress 6.56)
sc = bpy.context.scene
report = {}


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
            c = sum((v.co for v in comp), comp[0].co * 0) / len(comp)
            small += comp; sizes.append([len(comp), [round(x, 4) for x in c]])
    bmesh.ops.delete(bm, geom=small, context="VERTS")
    bm.to_mesh(o.data); bm.free()
    report[name + "_crumbs"] = {"islands": len(sizes), "verts": len(small),
                                "list": sorted(sizes, key=lambda s: -s[0])}
    for _ in range(4):
        if len(o.data.polygons) <= n * 1.05:
            break
        d = o.modifiers.new("dec", "DECIMATE"); d.ratio = n / len(o.data.polygons); d.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier="dec")
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.mesh.quads_convert_to_tris()
    bpy.ops.object.mode_set(mode="OBJECT")
    bm = bmesh.new(); bm.from_mesh(o.data)
    for _ in range(3):                      # decimation can leave non-manifold fans: drop them, fill, re-triangulate
        bad = {f for e in bm.edges if not e.is_manifold for f in e.link_faces}
        if not bad:
            break
        bmesh.ops.delete(bm, geom=list(bad), context="FACES")
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
        bmesh.ops.holes_fill(bm, edges=bm.edges, sides=0)
        bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(o.data)
    report[name] = {"tris": len(o.data.polygons), "verts": len(o.data.vertices),
                    "open_edges": sum(1 for e in bm.edges if not e.is_manifold)}
    bm.free()
    return o


lows = {nm: low(sc.objects[SRC[nm]], nm, BUDGET[nm]) for nm in BUDGET}
figure = [lows["lo_body"], lows["lo_head"]]
zmin = min(min(v.co.z for v in o.data.vertices) for o in figure)
zmax = max(max(v.co.z for v in o.data.vertices) for o in figure)
k = HEIGHT / (zmax - zmin)
S = Matrix.Translation((0, 0, -zmin * k)) @ Matrix.Scale(k, 4)
for o in list(sc.objects):
    if o.type != "MESH":
        continue
    o.matrix_world = S @ o.matrix_world
    bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
report["scale"] = k; report["gen_z"] = [zmin, zmax]
report["staff_top"] = max(v.co.z for v in lows["lo_staff"].data.vertices)
os.makedirs(W + "build", exist_ok=True)
for nm, o in lows.items():
    me = o.data; short = nm[3:]
    V = np.array([v.co[:] for v in me.vertices], np.float32); F = np.array([p.vertices[:] for p in me.polygons], np.int64)
    np.savez(W + "build/%s_lo.npz" % short, v=V, f=F)
    r = subprocess.run([PY, W + "src/xatlas_run.py", W + "build/%s_lo.npz" % short, W + "build/%s_uv.npz" % short, "2048"],
                       capture_output=True, text=True)
    print(r.stdout.strip(), r.stderr[-300:])
    UV = np.load(W + "build/%s_uv.npz" % short)["uv"].reshape(-1, 2)
    while me.uv_layers:
        me.uv_layers.remove(me.uv_layers[0])
    me.uv_layers.new(name="UVMap"); me.uv_layers.active.data.foreach_set("uv", UV.ravel())
    mt = bpy.data.materials.new("zhar_" + short); mt.use_nodes = True; me.materials.append(mt)
    bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.shade_smooth()
json.dump(report, open(W + "build/report.json", "w"), indent=1)
print("LOWS", json.dumps({k: v for k, v in report.items() if not k.endswith("_crumbs")}))
print("CRUMBS", json.dumps({k: (v["islands"], v["verts"]) for k, v in report.items() if k.endswith("_crumbs")}))
bpy.ops.wm.save_as_mainfile(filepath=OUT)
