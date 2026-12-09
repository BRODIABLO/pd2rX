"""Blender: master.blend + monster.json -> one contact-sheet row per mode (3/4 view), frames sampled like the classic
render (frame i at i / frames of the action), for checking the clips.

  blender -b master.blend -noaudio --python animsheet_bl.py -- monster.json out_dir [view_yaw_deg]
"""
import json
import math
import os
import sys

import bpy
import mathutils

a = sys.argv[sys.argv.index("--") + 1:]
M = json.load(open(a[0])); out = os.path.abspath(a[1]); yaw = math.radians(float(a[2]) if len(a) > 2 else 45)
os.makedirs(out, exist_ok=True)
sc = bpy.context.scene
rig = bpy.data.objects["rig"]
for o in sc.objects:
    o.hide_render = o.type == "MESH" and o.name != "iskatu"
sc.render.engine = "BLENDER_WORKBENCH"
sh = sc.display.shading
sh.light = "STUDIO"; sh.color_type = "TEXTURE"; sh.show_cavity = True
sc.render.resolution_x, sc.render.resolution_y = 300, 300
sc.world = sc.world or bpy.data.worlds.new("w"); sc.world.color = (0.12, 0.12, 0.13)
cam = bpy.data.objects.new("acam", bpy.data.cameras.new("acam"))
sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = "ORTHO"; cam.data.ortho_scale = 14
d = mathutils.Vector((-math.sin(yaw), math.cos(yaw), -0.35)).normalized()  # looking at its front-left
cam.location = mathutils.Vector((0, 0.5, 3.6)) - 40 * d
cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
for mode, m in M["modes"].items():
    act = bpy.data.actions[m["clip"]]
    rig.animation_data.action = act
    f0, f1 = act.frame_range
    nf = int(m["frames"])
    for i in range(nf):
        fr = f0 + (f1 - f0) * (i / nf if nf > 1 else 0.0)
        fi = math.floor(fr); sc.frame_set(fi, subframe=fr - fi)
        sc.render.filepath = os.path.join(out, "%s_%02d.png" % (mode, i))
        bpy.ops.render.render(write_still=True)
print("SHEET done")
