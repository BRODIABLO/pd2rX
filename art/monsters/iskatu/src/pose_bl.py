"""Blender: master.blend -> rest and stress-pose renders of LOD0 (front, side, 3/4), to check the skin weights.

  blender -b master.blend -noaudio --python pose_bl.py -- out_prefix
"""
import math
import sys

import bpy
import mathutils

pre = sys.argv[sys.argv.index("--") + 1]
sc = bpy.context.scene
rig = bpy.data.objects["rig"]
for o in sc.objects:
    o.hide_render = o.type == "MESH" and o.name != "iskatu"
sc.render.engine = "BLENDER_WORKBENCH"
sh = sc.display.shading
sh.light = "STUDIO"; sh.color_type = "SINGLE"; sh.single_color = (0.18, 0.22, 0.42)
sh.show_cavity = True; sh.cavity_type = "BOTH"
sc.render.resolution_x, sc.render.resolution_y = 700, 800
sc.world = sc.world or bpy.data.worlds.new("w"); sc.world.color = (0.14, 0.14, 0.14)
cam = bpy.data.objects.new("pcam", bpy.data.cameras.new("pcam"))
sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = "ORTHO"; cam.data.ortho_scale = 12.5
POSE = {  # bone: (axis, degrees) in the bone's local frame
    "L_DemonArm_UpperArm": ("X", -70), "L_DemonArm_ForeArm": ("X", -60),
    "R_DemonArm_UpperArm": ("Z", 40),
    "L_DemonLeg_Thigh": ("X", -50), "L_DemonLeg_Calf": ("X", 70),
    "DemonBackCloth_back_cloth1": ("Z", 30), "DemonBackCloth_back_cloth2": ("Z", 30),
    "jaw": ("X", 25), "DemonNeck_neck2": ("X", 15), "DemonSpine_spine1": ("Y", 20),
}
for posed in (False, True):
    for b in rig.pose.bones:
        b.rotation_mode = "XYZ"; b.rotation_euler = (0, 0, 0)
    if posed:
        for n, (ax, deg) in POSE.items():
            rig.pose.bones[n].rotation_euler["XYZ".index(ax)] = math.radians(deg)
    bpy.context.view_layer.update()
    for name, (x, y) in {"front": (0, -30), "side": (30, 0), "q": (21, -21)}.items():
        cam.location = (x, y + 1.0, 4.9)
        cam.rotation_euler = mathutils.Vector((-x, -y, 0)).normalized().to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = "%s_%s_%s.png" % (pre, "pose" if posed else "rest", name)
        bpy.ops.render.render(write_still=True)
print("POSE done")
