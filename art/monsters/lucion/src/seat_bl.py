# Head seat check: body.tex.glb + head.tex.glb under head_xf.npz (body = s R head + t), 4 views cropped to the head.
# Lucion only (paths, crop). blender -b -P seat_bl.py -- out_prefix [zcut]
import bpy, sys, math, numpy as np, os
from mathutils import Vector, Matrix
A = sys.argv[sys.argv.index("--") + 1:]; out = os.path.abspath(A[0])
bpy.ops.wm.read_factory_settings(use_empty=True); sc = bpy.context.scene
W = os.environ["LUCION_RUN"].rstrip("/") + "/" + "image3d/"
def imp(f):
    before = set(sc.objects); bpy.ops.import_scene.gltf(filepath=W + f); return [o for o in set(sc.objects) - before if o.type == "MESH"]
body = imp("body.tex.glb"); head = imp("head.tex.glb")
x = np.load(W + "head_xf.npz"); s, R, t = float(x["s"]), x["R"], x["t"]
M = Matrix([[*(s * R[i]), t[i]] for i in range(3)] + [[0, 0, 0, 1]])
for o in head: o.matrix_world = M @ o.matrix_world
c = Vector((0, 0, 0.40)); size = 0.30
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = "ORTHO"; cam.data.ortho_scale = size
for i, (rx, rz) in enumerate(((60, 30), (40, -60))):
    l = bpy.data.objects.new("l%d" % i, bpy.data.lights.new("l%d" % i, "SUN")); sc.collection.objects.link(l)
    l.data.energy = 3.0 if i == 0 else 1.2; l.rotation_euler = (math.radians(rx), 0, math.radians(rz))
sc.world = bpy.data.worlds.new("w"); sc.world.use_nodes = True
sc.world.node_tree.nodes["Background"].inputs[0].default_value = (0.35, 0.35, 0.37, 1)
sc.render.engine = "BLENDER_EEVEE_NEXT"; sc.render.resolution_x = sc.render.resolution_y = 512
sc.view_settings.view_transform = "Standard"
for hide_body in (False, True):
    for o in body: o.hide_render = hide_body
    for name, az in (("front", 0), ("side", 90), ("tq", 45), ("back", 180)):
        a = math.radians(az); cam.location = c + Vector((math.sin(a), -math.cos(a), 0)) * 2
        cam.rotation_euler = (math.radians(90), 0, a)
        sc.render.filepath = "%s_%s%s.png" % (out, "headonly_" if hide_body else "", name); bpy.ops.render.render(write_still=True)
