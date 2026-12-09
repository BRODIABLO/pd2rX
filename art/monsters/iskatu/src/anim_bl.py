"""Blender: master.blend -> one action per Iskatu clip (neutral, walk, attack1, skill1, gethit, death, dead).

  blender -b master.blend -noaudio --python anim_bl.py

Poses are keyed at fractions t of the clip (action frames 0..100); the export and the classic render stretch the action
to the mode's length, so t = event frame / frames: A1 strikes at 7/14 = 0.5, S1 releases at 7/10 = 0.7.
Rotations are given about rest-pose axes in rig space (x = its left, y = back, z = up; +x pitches a raised bone
forward and a hanging bone back; +z turns the chest to its left). Looping clips end on their first pose.
The death fall is grounded: from t >= 0.7 the cog is lowered until the posed mesh's lowest point touches z = 0.
"""
import math

import bpy
from mathutils import Matrix, Quaternion, Vector

rig = bpy.data.objects["rig"]
body = bpy.data.objects["iskatu"]
PB = rig.pose.bones
for old in list(bpy.data.actions):  # re-running replaces the clips
    bpy.data.actions.remove(old)
AX = {"x": Vector((1, 0, 0)), "y": Vector((0, 1, 0)), "z": Vector((0, 0, 1))}
SIDES = {"L": 1, "R": -1}


def mirror(pose, side):
    """Pose written for the character's left ("L_" bones) -> the same motion on side ("L" or "R"):
    mirroring across x flips the sign of y and z rotations and of x translation."""
    out = {}
    for n, spec in pose.items():
        s = SIDES[side]
        rots = [(a, d if a == "x" else d * s) for a, d in spec.get("rot", [])]
        out[side + "_" + n] = {"rot": rots}
    return out


def both(pose_l, pose_r=None):
    """Left pose on L_, and pose_r (or the mirror of pose_l) on R_."""
    out = mirror(pose_l, "L")
    out.update(mirror(pose_r if pose_r is not None else pose_l, "R"))
    return out


def R(*rots):
    return {"rot": list(rots)}


def apply(pose):
    for pb in PB:
        pb.rotation_mode = "QUATERNION"
        pb.rotation_quaternion = (1, 0, 0, 0)
        pb.location = (0, 0, 0)
    for n, spec in pose.items():
        pb = PB[n]
        M = pb.bone.matrix_local.to_3x3()
        q = Quaternion()
        for ax, deg in spec.get("rot", []):
            q = Quaternion(AX[ax], math.radians(deg)) @ q
        pb.rotation_quaternion = (M.inverted() @ q.to_matrix() @ M).to_quaternion()
        if "loc" in spec:
            pb.location = M.inverted() @ Vector(spec["loc"])


def lowest():
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    ev = body.evaluated_get(dg)
    me = ev.to_mesh()
    z = min((ev.matrix_world @ v.co).z for v in me.vertices)
    ev.to_mesh_clear()
    return z


def key(act, t, pose, ground=False):
    apply(pose)
    if ground:
        dz = -lowest()
        spec = pose.setdefault("cog", {"rot": []})
        spec["loc"] = list(Vector(spec.get("loc", (0, 0, 0))) + Vector((0, 0, dz)))
        apply(pose)
    f = t * 100
    for pb in PB:
        pb.keyframe_insert("rotation_quaternion", frame=f, group=pb.name)
        pb.keyframe_insert("location", frame=f, group=pb.name)


def merge(*poses):
    out = {}
    for p in poses:
        for n, spec in p.items():
            o = out.setdefault(n, {"rot": []})
            o["rot"] = o["rot"] + spec.get("rot", [])
            if "loc" in spec:
                o["loc"] = list(Vector(o.get("loc", (0, 0, 0))) + Vector(spec["loc"]))
    return out


TAIL = ["back_cloth_BASE", "DemonBackCloth_back_cloth0", "DemonBackCloth_back_cloth1", "DemonBackCloth_back_cloth2",
        "DemonBackCloth_back_cloth3"]


def tail(swing, lift=0.0):
    """Side swing and lift (deg, + raises the tail), each the total at the tip: rotations add down the chain, so the
    swing is spread toward the tip and the lift is taken mostly at the root."""
    sw, lf = (0.06, 0.12, 0.2, 0.28, 0.34), (0.6, 0.15, 0.1, 0.1, 0.05)
    return {n: R(("z", swing * sw[i]), ("x", lift * lf[i])) for i, n in enumerate(TAIL)}


def clip(name, keys, loop=False):
    act = bpy.data.actions.new(name)
    act.use_fake_user = True
    rig.animation_data_create()
    rig.animation_data.action = act
    for t, pose, *g in keys:
        key(act, t, pose, ground=bool(g and g[0]))
    if loop:
        key(act, 1.0, keys[0][1])
    for fc in act.fcurves:
        for kp in fc.keyframe_points:
            kp.interpolation = "BEZIER"
    act.frame_range = (0, 100)
    act.use_frame_range = True
    print("clip", name, len(keys) + (1 if loop else 0), "keys")


# --- neutral: breathing, slow tail swish, claws flex ------------------------------------------------------------
def neutral(ph):
    s = math.sin(2 * math.pi * ph)
    return merge(
        {"DemonSpine_spine3": R(("x", -1.5 * s)), "chest": R(("x", -1.0 * s)), "DemonNeck_neck2": R(("x", 2.0 * s)),
         "jaw": R(("x", 3 + 2 * s)), "cog": {"rot": [], "loc": (0, 0, -0.03 * (1 + s))}},
        both({"DemonArm_UpperArm": R(("y", -2 * s)), "DemonArm_ForeArm": R(("x", -6 - 3 * s)),
              "DemonLeg_Thigh": R(("x", -3)), "DemonLeg_Calf": R(("x", 5)), "DemonLeg_Ankle": R(("x", -2))}),
        tail(30 * math.sin(2 * math.pi * ph - 0.8)))


clip("neutral", [(0.0, neutral(0)), (0.25, neutral(0.25)), (0.5, neutral(0.5)), (0.75, neutral(0.75))], loop=True)


# --- walk: plantigrade stride, counter-swinging arms, tail sway --------------------------------------------------
def stride(front, back, ph):
    """front/back: 'L'/'R' leg forward at contact; ph 0 = contact, 0.5 = passing."""
    if ph == 0:
        legs = {front: [("DemonLeg_Thigh", -28), ("DemonLeg_Calf", 8), ("DemonLeg_Ankle", 18)],
                back: [("DemonLeg_Thigh", 20), ("DemonLeg_Calf", 22), ("DemonLeg_Ankle", 6)]}
        bob, arm = -0.08, 16
    else:
        legs = {front: [("DemonLeg_Thigh", -4), ("DemonLeg_Calf", 6), ("DemonLeg_Ankle", -2)],
                back: [("DemonLeg_Thigh", -22), ("DemonLeg_Calf", 55), ("DemonLeg_Ankle", -18)]}
        bob, arm = 0.06, 0
    pose = {"cog": {"rot": [], "loc": (0, 0, bob)}, "DemonSpine_spine0": R(("x", 6))}
    for side, js in legs.items():
        for n, d in js:
            pose[side + "_" + n] = R(("x", d))
    s = 1 if front == "L" else -1
    pose["L_DemonArm_UpperArm"] = R(("x", arm * s))
    pose["R_DemonArm_UpperArm"] = R(("x", -arm * s))
    pose["L_DemonArm_ForeArm"] = R(("x", -12 - 6 * s * (arm > 0)))
    pose["R_DemonArm_ForeArm"] = R(("x", -12 + 6 * s * (arm > 0)))
    pose["DemonSpine_spine1"] = R(("z", 5 * s if arm else 0))
    pose["pelvis"] = R(("z", -4 * s if arm else 0))
    return merge(pose, tail(-35 * s if arm else 0))


clip("walk", [(0.0, stride("L", "R", 0)), (0.25, stride("L", "R", 0.5)),
              (0.5, stride("R", "L", 0)), (0.75, stride("R", "L", 0.5))], loop=True)

# --- attack1: right-claw swipe, hit at 0.5 ----------------------------------------------------------------------
stance = both({"DemonLeg_Thigh": R(("x", -12)), "DemonLeg_Calf": R(("x", 16)), "DemonLeg_Ankle": R(("x", -4))},
              {"DemonLeg_Thigh": R(("x", 10)), "DemonLeg_Calf": R(("x", 12)), "DemonLeg_Ankle": R(("x", 2))})
wind = merge(stance, {
    "cog": {"rot": [], "loc": (0, 0, -0.12)},
    "DemonSpine_spine0": R(("x", -6)), "DemonSpine_spine1": R(("z", -18)), "DemonSpine_spine3": R(("z", -10)),
    "DemonNeck_neck2": R(("z", 12), ("x", -8)), "jaw": R(("x", 18)),
    "R_DemonArm_UpperArm": R(("y", 65), ("x", 30)), "R_DemonArm_ForeArm": R(("x", -45)),
    "L_DemonArm_UpperArm": R(("x", -25)), "L_DemonArm_ForeArm": R(("x", -30)),
}, tail(50, 25))
strike = merge(stance, {
    "cog": {"rot": [], "loc": (0, -0.25, -0.2)},
    "DemonSpine_spine0": R(("x", 14)), "DemonSpine_spine1": R(("z", 22)), "DemonSpine_spine3": R(("z", 10)),
    "DemonNeck_neck2": R(("z", -10), ("x", 4)), "jaw": R(("x", 26)),
    "R_DemonArm_UpperArm": R(("x", -80), ("y", 25)), "R_DemonArm_ForeArm": R(("x", -8)),
    "L_DemonArm_UpperArm": R(("x", 15)), "L_DemonArm_ForeArm": R(("x", -20)),
}, tail(-60, 12))
follow = merge(stance, {
    "cog": {"rot": [], "loc": (0, -0.2, -0.18)},
    "DemonSpine_spine0": R(("x", 12)), "DemonSpine_spine1": R(("z", 28)), "DemonSpine_spine3": R(("z", 12)),
    "jaw": R(("x", 14)), "R_DemonArm_UpperArm": R(("x", -45), ("y", -15)), "R_DemonArm_ForeArm": R(("x", -18)),
    "L_DemonArm_UpperArm": R(("x", 18)), "L_DemonArm_ForeArm": R(("x", -18)),
}, tail(-70, 6))
clip("attack1", [(0.0, neutral(0)), (0.3, wind), (0.42, merge(wind, {"R_DemonArm_UpperArm": R(("x", 8))})),
                 (0.5, strike), (0.64, follow), (1.0, neutral(0))])

# --- skill1: arms flung up, roar, thrust forward at 0.7 ---------------------------------------------------------
raise_ = merge({
    "cog": {"rot": [], "loc": (0, 0.1, 0.05)},
    "DemonSpine_spine0": R(("x", -10)), "DemonSpine_spine3": R(("x", -6)), "DemonNeck_neck2": R(("x", -22)),
    "jaw": R(("x", 30)),
}, both({"DemonArm_UpperArm": R(("y", -75), ("x", 10)), "DemonArm_ForeArm": R(("y", -35)),
         "DemonLeg_Thigh": R(("x", -5)), "DemonLeg_Calf": R(("x", 8))}), tail(0, 45))
thrust = merge({
    "cog": {"rot": [], "loc": (0, -0.3, -0.15)},
    "DemonSpine_spine0": R(("x", 16)), "DemonSpine_spine3": R(("x", 6)), "DemonNeck_neck2": R(("x", 8)),
    "jaw": R(("x", 32)),
}, both({"DemonArm_UpperArm": R(("x", -72), ("y", 22)), "DemonArm_ForeArm": R(("x", -10)),
         "DemonLeg_Thigh": R(("x", -14)), "DemonLeg_Calf": R(("x", 18)), "DemonLeg_Ankle": R(("x", -4))}),
    tail(0, -18))
clip("skill1", [(0.0, neutral(0)), (0.4, raise_), (0.55, merge(raise_, {"DemonNeck_neck2": R(("x", -6))})),
                (0.7, thrust), (0.82, thrust), (1.0, neutral(0))])

# --- gethit: flinch back -----------------------------------------------------------------------------------------
flinch = merge({
    "cog": {"rot": [], "loc": (0, 0.18, -0.05)},
    "DemonSpine_spine0": R(("x", -14)), "DemonSpine_spine3": R(("x", -8)), "DemonNeck_neck2": R(("x", -16), ("z", 8)),
    "jaw": R(("x", 18)),
}, both({"DemonArm_UpperArm": R(("y", -22), ("x", -10)), "DemonArm_ForeArm": R(("x", -25)),
         "DemonLeg_Thigh": R(("x", -6)), "DemonLeg_Calf": R(("x", 10))}), tail(20, 30))
clip("gethit", [(0.0, neutral(0)), (0.3, flinch), (1.0, neutral(0))])

# --- death: recoil, knees buckle, fall forward face-down -----------------------------------------------------------
buckle = merge({
    "cog": {"rot": [], "loc": (0, -0.2, -1.3)},
    "DemonSpine_spine0": R(("x", 22)), "DemonNeck_neck2": R(("x", 12)), "jaw": R(("x", 22)),
}, both({"DemonLeg_Thigh": R(("x", -55)), "DemonLeg_Calf": R(("x", 95)), "DemonLeg_Ankle": R(("x", -30)),
         "DemonArm_UpperArm": R(("x", -30), ("y", -10)), "DemonArm_ForeArm": R(("x", -30))}), tail(30, 0))
tip = merge({
    "cog": {"rot": [("x", 45)], "loc": (0, -1.2, -2.2)},
    "DemonSpine_spine0": R(("x", 12)), "DemonNeck_neck2": R(("x", -10)), "jaw": R(("x", 26)),
}, both({"DemonLeg_Thigh": R(("x", -30)), "DemonLeg_Calf": R(("x", 60)), "DemonLeg_Ankle": R(("x", -10)),
         "DemonArm_UpperArm": R(("x", -70), ("y", -25)), "DemonArm_ForeArm": R(("x", -20))}), tail(-30, -40))


def down(bounce):
    return merge({
        "cog": {"rot": [("x", 84 - bounce)], "loc": (0, -3.0, 0)},
        "DemonSpine_spine0": R(("x", 2)), "DemonNeck_neck2": R(("x", -18), ("z", 22)), "jaw": R(("x", 14)),
    }, both({"DemonLeg_Thigh": R(("x", 4)), "DemonLeg_Calf": R(("x", 10)), "DemonLeg_Ankle": R(("x", 25)),
             "DemonArm_UpperArm": R(("x", -95), ("y", -45)), "DemonArm_ForeArm": R(("x", -15))}),
        tail(50, -75))


clip("death", [(0.0, neutral(0)), (0.12, flinch), (0.35, buckle), (0.55, tip), (0.72, down(0), True),
               (0.8, down(6), True), (0.9, down(0), True), (1.0, down(0), True)])
clip("dead", [(0.0, down(0), True), (1.0, down(0), True)])

rig.animation_data.action = bpy.data.actions["neutral"]
bpy.ops.wm.save_mainfile()
print("ANIM done", [a.name for a in bpy.data.actions])
