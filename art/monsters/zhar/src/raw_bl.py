# Stage 1 (raw): the three TRELLIS.2 textured GLBs as generated, uncut, side by side, saved for stage_bl.py renders and
# printed bounds. Zhar only (part names). blender -b --factory-startup -P raw_bl.py -- out.blend
import bpy, sys, os
from mathutils import Vector
OUT = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
W = os.path.join(os.environ["ZHAR_RUN"], "image3d/")
bpy.ops.wm.read_factory_settings(use_empty=True)
x = 0.0
for nm in [n for n in ("body", "head", "staff") if os.path.exists(W + n + ".tex.glb")]:
    before = set(bpy.context.scene.objects)
    bpy.ops.import_scene.gltf(filepath=W + nm + ".tex.glb")
    ms = [o for o in set(bpy.context.scene.objects) - before if o.type == "MESH"]
    o = ms[0]; o.name = nm
    bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    me = o.data
    lo = Vector([min(v.co[i] for v in me.vertices) for i in range(3)]); hi = Vector([max(v.co[i] for v in me.vertices) for i in range(3)])
    print("RAW", nm, len(ms), "objs", len(me.vertices), "v", len(me.polygons), "f", "lo", tuple(round(c, 3) for c in lo), "hi", tuple(round(c, 3) for c in hi),
          "mats", [m.name for m in me.materials])
bpy.ops.wm.save_as_mainfile(filepath=OUT)
