"""Blender 4.5: blender -b master.blend -noaudio --python anim_bl.py

Replace only the seven Iskatu actions. Keys use zero-based game frames, normalized
to Blender 0..100 for both exporters. Angles are degrees around rest axes in
armature space (+X left, -Y forward, Z up). No translation of the game root.
"""

import math

import bpy
from mathutils import Euler, Matrix, Quaternion, Vector

rig = bpy.data.objects["rig"]
body = bpy.data.objects["iskatu"]
bones = rig.pose.bones
rig.animation_data_create()
rig.animation_data.action = None
for pb in bones:
    pb.matrix_basis = Matrix.Identity(4)
    pb.rotation_mode = "QUATERNION"


def turn(x=0, y=0, z=0):
    return Euler(tuple(map(math.radians, (x, y, z)))).to_quaternion()


def spine(pitch, roll, twist, look, jaw):
    pose = {"jaw": turn(jaw)}
    for i, w in zip("013", (0.4, 0.35, 0.25)):
        pose["DemonSpine_spine" + i] = turn(pitch * w, roll * w, twist * w)
    for i, w in zip("012", (0.3, 0.3, 0.4)):
        pose["DemonNeck_neck" + i] = turn(*(angle * w for angle in look))
    return pose


def arm(side, pitch, spread, elbow, sweep=0, wrist=0, lift=0, curl=5):
    # Positive spread moves the elbow out, sweep brings the hand across the chest.
    s = 1 if side == "L" else -1
    prefix = side + "_DemonArm_"
    pose = {
        side + "_DemonClav_Clavicle": turn(0, -s * lift, -s * sweep * 0.2),
        prefix + "UpperArm": turn(pitch, -s * spread, -s * sweep),
        prefix + "ForeArm": turn(elbow, s * sweep * 0.3),
        prefix + "Wrist": turn(wrist, s * curl),
    }
    for finger in "ABCD":
        for joint in "AB":
            pose[prefix + "finger_" + finger + "_" + joint] = turn(-curl * 0.4, s * curl)
    return pose


def tail(yaw, lift, tip):
    # The weighted tip is a sibling of link 0 on this donor. Follow link 3
    # explicitly so the distal vertices travel with the last section.
    pose = {"back_cloth_BASE": turn(lift, 0, yaw * 0.3)}
    for i in range(4):
        pose["DemonBackCloth_back_cloth" + str(i)] = turn(tip * 0.25, 0, yaw * 0.175)
    return pose


def leg(side, hip_shift, pelvis, forward, height, toe):
    """Solve a planted ankle from the fitted thigh and shin, with the knee out."""
    prefix = side + "_DemonLeg_"
    thigh, calf, ankle = [prefix + n for n in ("Thigh", "Calf", "Ankle")]
    a, b, c = [bones[n].bone.head_local for n in (thigh, calf, ankle)]
    origin = bones["pelvis"].bone.head_local
    hip = origin + hip_shift + pelvis @ (a - origin)
    target = c + Vector((0, -forward, height))
    direction = (target - hip).normalized()
    u, v = b - a, c - b
    d = min((target - hip).length, u.length + v.length - 0.001)
    along = (u.length_squared - v.length_squared + d * d) / (2 * d)
    pole = Vector((0.32 if side == "L" else -0.32, -1, 0))
    out = (pole - direction * pole.dot(direction)).normalized()
    knee = direction * along + out * math.sqrt(u.length_squared - along**2)
    upper = u.rotation_difference(knee)
    lower = v.rotation_difference(direction * d - knee)
    return {
        thigh: pelvis.inverted() @ upper,
        calf: upper.inverted() @ lower,
        ankle: lower.inverted() @ turn(toe),
        prefix + "Ball": turn(-toe * 0.8),
    }


def stance(shift, yaw=0, left=(0.35, 0, 0), right=(-0.35, 0, 0)):
    pelvis = turn(0, 0, yaw)
    offset = Vector(shift)
    return {"offset": offset, "pelvis": pelvis} | leg("L", offset, pelvis, *left) | leg("R", offset, pelvis, *right)


def apply(pose):
    for pb in bones:
        m = pb.bone.matrix_local.to_3x3()
        q = pose.get(pb.name, Quaternion())
        pb.rotation_quaternion = (m.inverted() @ q.to_matrix() @ m).to_quaternion()
        pb.location = m.inverted() @ pose["offset"] if pb.name == "cog" else (0, 0, 0)
    bpy.context.view_layer.update()
    end = bones["back_cloth_base_END"]
    link = bones["DemonBackCloth_back_cloth3"]
    end.matrix = link.matrix @ link.bone.matrix_local.inverted() @ end.bone.matrix_local
    bpy.context.view_layer.update()


def clip(name, length, keys, loop=False):
    if name in bpy.data.actions:
        bpy.data.actions.remove(bpy.data.actions[name])
    action = bpy.data.actions.new(name)
    action.use_fake_user = True
    rig.animation_data.action = action
    if loop:
        keys[length] = keys[0]
    previous = {}
    for frame, pose in keys.items():
        apply(pose)
        if pose.get("ground"):
            mesh = body.evaluated_get(bpy.context.evaluated_depsgraph_get())
            floor = min((mesh.matrix_world @ v.co).z for v in mesh.data.vertices)
            cog = bones["cog"]
            cog.location = cog.location + cog.bone.matrix_local.to_3x3().inverted() @ Vector((0, 0, -floor))
        for pb in bones:
            q = pb.rotation_quaternion
            if pb.name in previous and previous[pb.name].dot(q) < 0:
                q.negate()
            previous[pb.name] = q.copy()
            pb.keyframe_insert("rotation_quaternion", frame=100 * frame / length, group=pb.name)
            if pb.name in ("cog", "back_cloth_base_END"):
                pb.keyframe_insert("location", frame=100 * frame / length, group=pb.name)
    if loop:
        for fc in action.fcurves:
            first, after, *_, before, last = fc.keyframe_points
            slope = (after.co.y - before.co.y) / (after.co.x + 100 - before.co.x)
            for k in (first, last):
                k.handle_left_type = k.handle_right_type = "FREE"
                step = after.co.x / 3
                k.handle_left = (k.co.x - step, k.co.y - step * slope)
                k.handle_right = (k.co.x + step, k.co.y + step * slope)
    action.frame_range = (0, 100)
    action.use_frame_range = True


def idle(t):
    wave = math.sin(math.tau * t / 8)
    lag = math.cos(math.tau * t / 8)
    return (
        stance((0.08 + 0.05 * lag, 0.02 * wave, -0.32 - 0.07 * wave), -4)
        | spine(12 + 3 * wave, 3 + lag, 8 + 3 * lag, (-9 - 2 * wave, -2, -7 + lag), 5 + 3 * lag)
        | arm("L", -15 + 3 * lag, 4, -20, 10, 12, 3, 7 + 3 * wave)
        | arm("R", 9 - 4 * wave, 9, -25, 5, 4 + 5 * lag, 0, 10 - 3 * lag)
        | tail(-18 + 12 * wave, 7 + lag, 4 * lag)
    )


hold = idle(0)
clip("neutral", 8, {i: idle(i) for i in range(8)}, loop=True)


def walk(i):
    # An even backward track under load, toe roll, heel pickup, then knee drive.
    feet = [
        (1.24, 0.06, -6),
        (0.62, 0, 0),
        (0, 0, 0),
        (-0.62, 0.06, 5),
        (-1.24, 0.34, 23),
        (-1.34, 0.72, 38),
        (-0.32, 0.8, 24),
        (0.86, 0.49, 4),
    ]
    t = math.tau * i / 8
    twist = math.cos(t - 0.35)
    return (
        stance((0.21 * math.sin(t), 0, [-0.48, -0.7, -0.4, -0.29][i % 4]), -9 * math.cos(t), feet[i], feet[(i + 4) % 8])
        | spine(
            21 + 3 * math.sin(2 * t - 0.6),
            5 * math.sin(t - 0.4),
            15 * twist,
            (-13 - 3 * math.sin(2 * t - 1), -3 * math.sin(t), -11 * twist),
            8,
        )
        | arm("L", 31 * twist - 4, 14, -19 + 10 * math.sin(t), 5, 8 * math.cos(t - 1))
        | arm("R", -31 * twist - 4, 14, -19 - 10 * math.sin(t), 5, -8 * math.cos(t - 1))
        | tail(28 * math.cos(t - 1.1), 10 + 2 * math.sin(2 * t), 7 * math.sin(t))
    )


clip("walk", 8, {i: walk(i) for i in range(8)}, loop=True)


def pose(shift, torso, left, right, trail):
    return stance(shift, torso[2] * 0.22) | spine(*torso) | arm("L", *left) | arm("R", *right) | tail(*trail)


# Lead with the elbow, then unfold the wrist through the hit, rake across
# the opposite knee and let the shoulders recover before the hand.
clip(
    "attack1",
    14,
    {
        0: hold,
        2: pose(
            (-0.23, 0.12, -0.62),
            (19, -8, -18, (-15, 4, 15), 10),
            (-26, 3, -23, 14),
            (26, 22, -33, -7, 17, 5),
            (8, 10, 0),
        ),
        4: pose(
            (-0.37, 0.25, -0.43),
            (-5, -13, -39, (5, 9, 28), 19),
            (-36, 4, -21, 12),
            (24, 66, -41, -8, 24, 14, -4),
            (30, 12, -5),
        ),
        5: pose(
            (-0.26, 0.18, -0.31),
            (-13, -9, -42, (7, 7, 33), 24),
            (-25, 5, -25, 9),
            (8, 84, -47, 0, 27, 16, -4),
            (37, 13, -6),
        ),
        6: pose(
            (0.02, -0.12, -0.42), (4, 2, -5, (-6, -3, 9), 29), (5, 9, -26), (-48, 49, -27, 11, 18, 13, 0), (39, 16, -7)
        ),
        7: pose(
            (0.28, -0.5, -0.69),
            (32, 11, 26, (-19, -6, -21), 31),
            (35, 15, -13),
            (-101, 4, -4, 19, -4, 6, -3),
            (9, 20, -5),
        ),
        8.5: pose(
            (0.42, -0.46, -0.79),
            (38, 16, 47, (-16, -7, -24), 23),
            (41, 11, -17),
            (-67, -4, -9, 35, -12, 1, 7),
            (-32, 17, 2),
        ),
        10: pose(
            (0.33, -0.26, -0.64),
            (31, 13, 42, (-19, -7, -26), 13),
            (22, 7, -24),
            (-37, 0, -19, 30, -9, 0, 14),
            (-48, 13, 1),
        ),
        12: pose(
            (0.05, 0.02, -0.39), (17, 4, 15, (-12, -4, -12), 7), (-8, 6, -24), (6, 14, -21, 4, 9, 0, 12), (-28, 9, 0)
        ),
        14: hold,
    },
)

# Draw in, open above the crest, then drive both palms down and forward.
clip(
    "skill1",
    10,
    {
        0: hold,
        1.6: pose(
            (0, -0.12, -0.82), (27, -3, -4, (-6, 1, 4), 11), (-25, 8, -31, 20, 18), (-18, 11, -36, 18, 20), (-6, 13, -6)
        ),
        3: pose(
            (0, 0.1, -0.44),
            (2, -5, -12, (-20, 2, 6), 18),
            (-36, 40, -49, 3, 14, 11),
            (-29, 33, -53, 2, 19, 9),
            (12, 14, 0),
        ),
        4.6: pose(
            (0, 0.19, -0.16),
            (-14, 2, 2, (-19, 0, 0), 29),
            (-12, 85, -28, 0, 5, 14, -5),
            (-15, 80, -31, 1, 9, 13, -5),
            (16, 14, 6),
        ),
        5.8: pose(
            (0.05, 0.09, -0.19),
            (-9, 4, 7, (-4, -2, -5), 31),
            (-30, 92, -27, 3, 1, 15, -5),
            (-25, 96, -25, 0, 0, 15, -5),
            (12, 10, 5),
        ),
        7: pose(
            (0.04, -0.54, -0.78),
            (30, 1, 5, (-23, 0, -3), 25),
            (-123, 5, -9, -6, -12, 3, -5),
            (-104, 1, -8, 9, -12, 3, -5),
            (-4, 19, -8),
        ),
        8: pose(
            (0.04, -0.42, -0.7),
            (34, 0, 5, (-21, 0, -3), 18),
            (-103, 9, -11, -5, -3),
            (-87, 4, -9, 7, -3),
            (-14, 20, -2),
        ),
        9: pose(
            (0.03, -0.18, -0.52),
            (20, 2, 7, (-15, 0, -4), 11),
            (-43, 12, -19, 5, 9),
            (-27, 14, -20, 2, 10),
            (-21, 12, 0),
        ),
        10: hold,
    },
)

# Head snaps sideways, arms drag behind the chest, knees catch the weight.
recoil = pose(
    (-0.24, 0.27, -0.41), (-16, -15, -26, (-15, -9, -16), 24), (-18, 17, -15, 2, 14), (21, 19, -18, -6, 19), (-9, 10, 4)
)
clip(
    "gethit",
    5,
    {
        0: hold,
        1: recoil,
        2: pose(
            (-0.37, 0.31, -0.69),
            (-8, -19, -29, (7, -4, 8), 21),
            (8, 33, -32, -4, 20),
            (28, 14, -42, -4, 4),
            (13, 16, -2),
        ),
        3: pose(
            (-0.24, 0.01, -0.79), (23, -8, -12, (3, 4, 15), 13), (6, 13, -41, 5, 8), (1, 5, -27, 7, -3), (16, 13, -6)
        ),
        4: pose((0, -0.09, -0.54), (20, 1, 8, (-13, 0, -3), 9), (-19, 3, -23, 13, 6), (-6, 5, -23, 8, 2), (-3, 8, 2)),
        5: hold,
    },
)


def collapse(tilt, travel, torso, left, right, knees, trail):
    result = (
        {"cog": turn(*tilt), "offset": Vector(travel), "ground": True}
        | spine(*torso)
        | arm("L", *left)
        | arm("R", *right)
        | tail(*trail)
    )
    for side, (thigh, calf, ankle) in zip("LR", knees):
        prefix = side + "_DemonLeg_"
        result[prefix + "Thigh"] = turn(thigh)
        result[prefix + "Calf"] = turn(calf)
        result[prefix + "Ankle"] = turn(ankle)
    return result


def prone(bounce=0, drag=0):
    return collapse(
        (89 - bounce, -6, -13),
        (-0.63, -1.44, 0),
        (-2, -3, -6, (-12 + drag * 0.4, 2, 46), 9 + drag),
        (-1 - drag * 0.4, 46, -5, -7, 14),
        (4, 35, -13, -7, 15),
        ((-7, 17, 54), (-4, 9, 58)),
        (39 + drag, -53 + drag, -4),
    )


# Knees give way before the chest. The bracing arm folds, the tail catches
# up after impact. DD shares the settled key exactly, including grounding.
corpse = prone()
clip(
    "death",
    23,
    {
        0: hold,
        2: recoil,
        4: pose(
            (-0.32, 0.31, -0.28),
            (-22, -9, -17, (-22, 1, -7), 31),
            (16, 38, -27, 0, 20),
            (12, 27, -45, 2, 11),
            (17, 18, 0),
        ),
        6: pose((-0.38, 0.04, -1.18), (9, -16, -7, (7, -9, -10), 25), (24, 26, -14), (13, 11, -22), (27, 22, -5)),
        7: pose((-0.31, -0.15, -1.39), (22, -13, -4, (14, -4, -9), 22), (5, 19, -16), (-11, 10, -20), (24, 23, -3)),
        8: collapse(
            (6, -7, -4),
            (-0.33, -0.39, 0),
            (28, -6, 2, (11, 2, -8), 19),
            (-12, 14, -18),
            (-33, 7, -21),
            ((-58, 128, 46), (-51, 130, 46)),
            (22, 19, -4),
        ),
        10: collapse(
            (16, -11, -7),
            (-0.46, -0.62, 0),
            (24, -6, -7, (-12, 4, 11), 21),
            (-35, 17, -21),
            (-64, 8, -12),
            ((-42, 133, 43), (-39, 132, 44)),
            (31, 16, 0),
        ),
        12: collapse(
            (38, -14, -10),
            (-0.55, -0.92, 0),
            (18, -2, -9, (-24, 3, 17), 23),
            (-48, 26, -12, -4),
            (-35, 24, -24, -7),
            ((-32, 100, 40), (-28, 95, 44)),
            (41, 5, 0),
        ),
        14: collapse(
            (65, -10, -12),
            (-0.6, -1.24, 0),
            (8, -5, -6, (-18, 2, 31), 17),
            (-25, 43, -6, -9),
            (0, 31, -19, -12),
            ((-14, 59, 44), (-13, 51, 48)),
            (46, -17, 1),
        ),
        15.5: prone(0, 13),
        16.7: prone(6, 8),
        18.5: prone(0, 3),
        20: corpse,
        23: corpse,
    },
)
clip("dead", 1, {0: corpse, 1: corpse})

rig.animation_data.action = bpy.data.actions["neutral"]
bpy.context.scene.frame_set(0)
bpy.ops.wm.save_mainfile()
