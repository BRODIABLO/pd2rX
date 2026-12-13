# Lucion only: a stress pose (wings raised and swept, side tails swung, arms forward) saved to rig/stress_extras.blend.
import bpy, math, os
rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
me = next(o for o in bpy.data.objects if o.type == "MESH" and any(m.type == "ARMATURE" for m in o.modifiers))
print("MESH", me.name)
P = rig.pose.bones
for b in P:   # from rest: only the wings and side tails move
    b.rotation_mode = "XYZ"; b.rotation_euler = (0, 0, 0); b.rotation_quaternion = (1, 0, 0, 0); b.location = (0, 0, 0); b.scale = (1, 1, 1)
print("ACTION", rig.animation_data.action.name if rig.animation_data and rig.animation_data.action else None)
if rig.animation_data: rig.animation_data.action = None
def rot(n, ax, deg):
    b = P[n]; b.rotation_mode = "XYZ"; r = list(b.rotation_euler); r["XYZ".index(ax)] += math.radians(deg); b.rotation_euler = r
for s in "LR":
    rot(s + "_SpiritArm_spirit_shoulder", "Z", 35); rot(s + "_SpiritArm_spirit_elbow", "X", 25)
    for k in ("index", "middle", "ring"):
        rot("%s_Spirit%s_spirit_%s2" % (s, k.capitalize(), k), "X", 15)
    for j, b in enumerate(("Leg_spirit_thigh", "Leg_spirit_knee", "Leg_spirit_ankle", "Leg_spirit_ball")):
        rot(s + "_Spirit" + b, "Z", 15)
bpy.ops.wm.save_as_mainfile(filepath=os.environ["LUCION_RUN"].rstrip("/") + "/" + "rig/stress_extras.blend")
