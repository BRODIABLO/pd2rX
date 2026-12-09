"""Blender: body.npz -> orthographic front / side / back / 3-4 renders (workbench, cavity) for comparing with the refs.

  blender -b --factory-startup -noaudio --python preview_bl.py -- body.npz out_prefix [extra.npz ...]
"""
import sys
import math
import bpy
import numpy as np

a = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
for path in [a[0]] + a[2:]:
    z = np.load(path, allow_pickle=True)
    me = bpy.data.meshes.new("m")
    me.from_pydata(z["verts"].tolist(), [], z["faces"].tolist())
    me.update()
    for p in me.polygons:
        p.use_smooth = True
    ob = bpy.data.objects.new("body", me)
    sc.collection.objects.link(ob)
sc.render.engine = "BLENDER_WORKBENCH"
sh = sc.display.shading
sh.light = "STUDIO"; sh.color_type = "SINGLE"; sh.single_color = (0.18, 0.22, 0.42)
sh.show_cavity = True; sh.cavity_type = "BOTH"
sc.render.resolution_x, sc.render.resolution_y = 700, 800
sc.render.film_transparent = False
sc.world = bpy.data.worlds.new("w"); sc.world.color = (0.14, 0.14, 0.14)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = "ORTHO"; cam.data.ortho_scale = 11.2
views = {"front": (0, -30, 0, 90), "side": (30, 0, 0, 90), "back": (0, 30, 0, 90), "q": (21, -21, 0, 90)}
for name, (x, y, zz, el) in views.items():
    cam.location = (x, y + (1.0 if name == "side" else 0), 4.9)
    d = -np.array([x, y, 0.0]); yaw = math.atan2(d[0], -d[1]) if (x or y) else 0
    cam.rotation_euler = (math.radians(90), 0, -yaw if False else math.atan2(x, -y) if False else 0)
    # point the camera at the body's axis
    import mathutils
    direction = mathutils.Vector((-x, -y, 0)).normalized()
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = "%s_%s.png" % (a[1], name)
    bpy.ops.render.render(write_still=True)
cam.data.ortho_scale = 2.6
sc.render.resolution_x, sc.render.resolution_y = 600, 500
for name, (x, y) in {"headfront": (0, -30), "headside": (30, 0), "headq": (18, -24)}.items():
    import mathutils
    cam.location = (x, y - 0.55, 8.35)
    cam.rotation_euler = mathutils.Vector((-x, -y, 0)).normalized().to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = "%s_%s.png" % (a[1], name)
    bpy.ops.render.render(write_still=True)
print("PREVIEW done")
