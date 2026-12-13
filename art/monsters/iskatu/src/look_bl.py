"""Blender: master.blend -> lit look renders of the textured LOD0 (front, side, back, 3/4, head 3/4) at rest.

  blender -b master.blend -noaudio --python look_bl.py -- out_prefix [action frame]
"""
import math
import sys

import bpy
import mathutils

a = sys.argv[sys.argv.index("--") + 1:]
pre = a[0]
sc = bpy.context.scene
rig = bpy.data.objects["rig"]
if len(a) > 2:
    rig.animation_data.action = bpy.data.actions[a[1]]; sc.frame_set(int(a[2]))
elif rig.animation_data:
    rig.animation_data.action = None
    for pb in rig.pose.bones:
        pb.matrix_basis.identity()
for o in sc.objects:
    o.hide_render = o.type == "MESH" and o.name != "iskatu"
sc.render.engine = "BLENDER_EEVEE_NEXT"
sc.render.resolution_x, sc.render.resolution_y = 700, 800
sc.world = sc.world or bpy.data.worlds.new("w")
sc.world.use_nodes = True
sc.world.node_tree.nodes["Background"].inputs[0].default_value = (0.05, 0.05, 0.06, 1)
sc.world.node_tree.nodes["Background"].inputs[1].default_value = 1.0
sc.view_settings.view_transform = "AgX"
for name, rot, e in (("key", (50, 0, -35), 4.0), ("rim", (60, 0, 160), 3.0), ("fill", (70, 0, 60), 1.0)):
    l = bpy.data.objects.new(name, bpy.data.lights.new(name, "SUN"))
    l.data.energy = e; l.rotation_euler = [math.radians(v) for v in rot]; sc.collection.objects.link(l)
cam = bpy.data.objects.new("lcam", bpy.data.cameras.new("lcam"))
sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = "ORTHO"
views = {"front": ((0, -30), 4.9, 11.2), "side": ((30, 0), 4.9, 11.2), "back": ((0, 30), 4.9, 11.2),
         "q": ((21, -21), 4.9, 11.2), "head": ((14, -20), 8.2, 3.2)}
for name, ((x, y), zc, sc_) in views.items():
    cam.data.ortho_scale = sc_
    off = 1.0 if name == "side" else (-0.6 if name == "head" else 0.0)
    cam.location = (x, y + off, zc)
    cam.rotation_euler = mathutils.Vector((-x, -y, 0)).normalized().to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = "%s_%s.png" % (pre, name)
    bpy.ops.render.render(write_still=True)
print("LOOK done")
