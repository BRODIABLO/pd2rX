# Four fixed orthographic views (front, side, tq, back) of one or more glbs, one camera/light/background for every stage.
# General (stage gate renders 1-6); candidate for `review stages` input. blender -b -P view_bl.py -- out_prefix [--clay] a.glb ...
import bpy, sys, math
from mathutils import Vector
A = sys.argv[sys.argv.index("--") + 1:]
out, clay, files = A[0], "--clay" in A, [a for a in A[1:] if a != "--clay"]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
for f in files:
    bpy.ops.import_scene.gltf(filepath=f)
ms = [o for o in sc.objects if o.type == "MESH"]
if clay:
    m = bpy.data.materials.new("clay"); m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.6, 0.6, 0.6, 1)
    for o in ms: o.data.materials.clear(); o.data.materials.append(m)
pts = [o.matrix_world @ Vector(c) for o in ms for c in o.bound_box]
lo = Vector((min(p[i] for p in pts) for i in range(3))); hi = Vector((max(p[i] for p in pts) for i in range(3)))
c = (lo + hi) / 2; size = max(hi - lo)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = "ORTHO"; cam.data.ortho_scale = size * 1.05
for i, (rx, rz) in enumerate(((60, 30), (40, -60))):
    l = bpy.data.objects.new("l%d" % i, bpy.data.lights.new("l%d" % i, "SUN")); sc.collection.objects.link(l)
    l.data.energy = 3.0 if i == 0 else 1.2; l.rotation_euler = (math.radians(rx), 0, math.radians(rz))
sc.world = bpy.data.worlds.new("w"); sc.world.use_nodes = True
sc.world.node_tree.nodes["Background"].inputs[0].default_value = (0.35, 0.35, 0.37, 1)
sc.render.engine = "BLENDER_EEVEE_NEXT"; sc.render.resolution_x = sc.render.resolution_y = 768
sc.view_settings.view_transform = "Standard"
up = 2  # glTF imports +Y up as Blender +Z; the generator's front faces -Y
for name, az in (("front", 0), ("side", 90), ("tq", 45), ("back", 180)):
    a = math.radians(az); d = Vector((math.sin(a), -math.cos(a), 0))
    cam.location = c + d * size * 3
    cam.rotation_euler = (math.radians(90), 0, a)
    sc.render.filepath = bpy.path.abspath("//") + "%s_%s.png" % (out, name) if False else "%s_%s.png" % (__import__("os").path.abspath(out), name); bpy.ops.render.render(write_still=True)
