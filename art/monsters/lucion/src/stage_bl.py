# Stage renders from a .blend: the named objects only, 4 fixed views (front, side, tq, back) + a head close-up, clay or
# as textured. General. blender -b file.blend -P stage_bl.py -- out_prefix clay|tex obj1,obj2
import bpy, sys, math, os
from mathutils import Vector
A = sys.argv[sys.argv.index("--") + 1:]
out, mode, names = os.path.abspath(A[0]), A[1], A[2].split(",")
sc = bpy.context.scene
for o in sc.objects:
    o.hide_render = o.name not in names
ms = [sc.objects[n] for n in names]
if mode == "clay":
    m = bpy.data.materials.new("clay"); m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.6, 0.6, 0.6, 1)
    for o in ms:
        o.data.materials.clear(); o.data.materials.append(m)
pts = [o.matrix_world @ Vector(c) for o in ms for c in o.bound_box]
lo = Vector([min(p[i] for p in pts) for i in range(3)]); hi = Vector([max(p[i] for p in pts) for i in range(3)])
c = (lo + hi) / 2; size = max(hi - lo)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = "ORTHO"; cam.data.clip_end = 1000
for i, (rx, rz) in enumerate(((60, 30), (40, -60))):
    l = bpy.data.objects.new("l%d" % i, bpy.data.lights.new("l%d" % i, "SUN")); sc.collection.objects.link(l)
    l.data.energy = 3.0 if i == 0 else 1.2; l.rotation_euler = (math.radians(rx), 0, math.radians(rz))
sc.world = bpy.data.worlds.new("w"); sc.world.use_nodes = True
sc.world.node_tree.nodes["Background"].inputs[0].default_value = (0.35, 0.35, 0.37, 1)
sc.render.engine = "BLENDER_EEVEE_NEXT"; sc.render.resolution_x = sc.render.resolution_y = 768
sc.view_settings.view_transform = "Standard"
head_c = Vector((c.x, c.y, hi.z - size * 0.12))
for name, az, cc, sz in (("front", 0, c, size), ("side", 90, c, size), ("tq", 45, c, size), ("back", 180, c, size),
                         ("head", 0, head_c, size * 0.3), ("headside", 90, head_c, size * 0.3)):
    a = math.radians(az); cam.data.ortho_scale = sz * 1.05
    cam.location = cc + Vector((math.sin(a), -math.cos(a), 0)) * size * 3
    cam.rotation_euler = (math.radians(90), 0, a)
    sc.render.filepath = "%s_%s.png" % (out, name); bpy.ops.render.render(write_still=True)
