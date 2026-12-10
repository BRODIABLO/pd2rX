# Zhar Phase 3 hand keys over the native summoner clips (clips_bl --native). Blender -b master.blend -P src/keys_bl.py
# Per clip: world-axis offsets per bone at clip fractions u (Blender world: +X pitches an upward bone forward / a hanging
# bone back, +Y leans up-pointing bones to his left and raises his right arm, +Z turns to his left), finger curls about
# the knuckle line, staff upright/aim pulls on wrist_R, IK targets for the hands (plant, two-hand grip, left hand),
# ease-in/out and leg damping passes over the native body, a hand-keyed staff fall in death and grounding. Touched bones are re-keyed on whole frames (donor fractional keys removed), one quaternion
# hemisphere. Zhar only; tuning numbers live in SPEC.
import bpy, math
from mathutils import Matrix, Vector, Quaternion

rig = bpy.data.objects['rig']
sc = bpy.context.scene
FR = 100
L_FING = ['hand_%s_0%d_L_JNT' % (f, k) for f in ('index', 'middle', 'ring', 'pinky') for k in (1, 2, 3)]

# rest hold additions (all clips start/end on these so the hold reads the same in every mode); head pitched up 8 so the
# face and eyes read under the hood at d0 (look review r3)
HOLD = {'shoulder_L_JNT': {'X': -22, 'Z': -6}, 'elbow_L_JNT': {'X': -50, 'Z': -18},
        'head_M_JNT': {'Y': 7, 'X': -8}}
CURL_HOLD = 18      # fingers slightly curled, "holding an invisible thread"
# held at their rest under the clavicles in every clip (the pads were collapsing with the native arm keys; owner rule)
REST = ['pauldron_L_JNT', 'pauldron_R_JNT', 'pauldronBuckle_FT_L_JNT', 'pauldronBuckle_BK_L_JNT',
        'pauldronBuckle_FT_R_JNT', 'pauldronBuckle_BK_R_JNT']


def K(*pts):
    return list(pts)


# clip -> {bone: {axis: [(u, deg), ...]}}, 'curl': [(u, deg)], 'upright'/'aim'/'aim2'/'plant'/'grip'/'lhand': [(u, w)],
# 'ease_in': u, 'ease_out': (u0, u1), 'bridge': (u0, u1) (slerp u0 -> u1 pose, native in between dropped),
# 'end': u (A1/S2: tail curve time .64..1 maps to game u .64..end, so the last game frame u=13/14 is at rest), 'damp': {bone: k} (rotation and location toward the clip's frame 0), 'drop': bool
# summoner's cast kicks the pelvis (root_main_00 38 deg, 0.5 back) and right leg (knee 38, ankle 42) back: the hip/knee
# weighted rear skirt balloons into a sack at d40 f2-5 (round 4 review, blocker 3). A1 and S2 keep the legs near rest.
LOW_DAMP = dict({b + s: .85 for b in ('hip_', 'knee_', 'knee_twist_01_', 'ankle_') for s in ('L_JNT', 'R_JNT')},
                root_main_00_M_JNT=.35)   # pelvis twist kept partly: it brings the hands together on the shaft

SPEC = {
    'neutral': {   # loop: breath lifts the chest, left fingers twitch and curl, a head tic and back (r4: amplified)
        'spine_02_M_JNT': {'X': K((0, 0), (.5, -2.5), (1, 0))},
        'spine_03_M_JNT': {'X': K((0, 0), (.5, -5), (1, 0))},
        'clavicle_L_JNT': {'Y': K((0, 0), (.5, -3.5), (1, 0))},
        'clavicle_R_JNT': {'Y': K((0, 0), (.5, 3.5), (1, 0))},
        'head_M_JNT': {'Y': K((0, 0), (.375, 0), (.47, 17), (.6, 3), (1, 0)),
                       'X': K((0, 0), (.375, 0), (.47, 7), (.62, -2), (.8, 0), (1, 0))},
        'wrist_L_JNT': {'X': K((0, 0), (.25, -10), (.5, 7), (.75, -6), (1, 0))},
        'curl': K((0, 0), (.125, 42), (.25, -14), (.5, 32), (.625, -8), (.875, 18), (1, 0)),
        'upright': K((0, 1), (1, 1)),
    },
    'skill1': {    # fold inward f0-5 (left arm across the chest), snap open at f7 (u .7): head thrown back, left hand
                   # flung out; settle f8-9 (ease_out spreads it over two frames)
        'spine_02_M_JNT': {'X': K((0, 0), (.5, 10), (.6, 10), (.7, -9), (.82, -3), (.9, 0))},
        'spine_03_M_JNT': {'X': K((0, 0), (.5, 10), (.6, 10), (.7, -10), (.82, -3), (.9, 0)),
                           'Z': K((0, 0), (.5, 8), (.7, -6), (.9, 0))},
        'head_M_JNT': {'X': K((0, 0), (.5, 18), (.6, 18), (.7, -42), (.8, -22), (.9, 0)),
                       'Y': K((0, 0), (.6, 0), (.7, -14), (.8, -6), (.9, 0))},
        'clavicle_L_JNT': {'X': K((0, 0), (.5, 10), (.7, -6), (.9, 0))},
        'clavicle_R_JNT': {'X': K((0, 0), (.5, 10), (.7, -6), (.9, 0))},
        'curl': K((0, 0), (.5, 30), (.62, 30), (.7, -35), (.8, -20), (.9, 0)),
        'upright': K((0, .9), (1, .9)),
        'lhand': K((0, 0), (.18, 1), (.56, 1), (.66, 0), (1, 0)), 'lhand_to': 'chest',
        'ease_out': (.72, .9),
    },
    'skill2': {    # rear back staff high on his right f0-5, left hand by the ear; thrust at f7 (u .5): crystal at the
                   # target (level, a little up: unlike A1's downward blow), left palm shoved forward beside it
        'spine_02_M_JNT': {'X': K((0, 0), (.3, -9), (.42, -9), (.5, 9), (.62, 8), (.85, 2), (1, 0)),
                           'Z': K((0, 0), (.3, -8), (.5, 6), (.75, 2), (1, 0))},
        'spine_03_M_JNT': {'X': K((0, 0), (.3, -8), (.42, -8), (.5, 7), (.62, 6), (.85, 2), (1, 0))},
        'head_M_JNT': {'X': K((0, 0), (.3, -10), (.5, -4), (.7, 0), (1, 0))},
        'shoulder_R_JNT': {'Y': K((0, 0), (.3, 34), (.42, 36), (.5, 0), (1, 0))},
        'aim2': K((0, 0), (.14, .5), (.28, 1), (.42, 1), (.5, 0), (1, 0)),
        'aim2_dir': (-0.55, 0.25, 0.8),     # windup: crystal high on his right, clear of the face
        'aim': K((0, 0), (.42, 0), (.5, .9), (.62, .85), (.85, 0), (1, 0)),
        'aim_dir': (-0.1, -1.0, 0.12),      # crystal at the target, level and a little up
        'shoulder_L_JNT': {'X': K((0, 0), (.3, 10), (.42, 12), (.5, 0), (1, 0))},
        'elbow_L_JNT': {'X': K((0, 0), (.3, 30), (.42, 30), (.5, 0), (1, 0))},
        'curl': K((0, 0), (.42, 25), (.5, -40), (.7, -15), (1, 0)),
        'lhand': K((0, 0), (.42, 0), (.5, 1), (.64, 1), (.8, 0), (1, 0)), 'lhand_to': 'palm',
        'ease_in': .14, 'ease_out': (.72, .92), 'end': .92, 'damp': LOW_DAMP,
        'upright': K((0, 1), (.1, 0), (.8, 0), (1, 1)),   # back to the rest hold by f13 (curve time, see 'end')
    },
    'attack1': {   # windup f0-5 staff back/up outside the right shoulder, body twists right; f7 heavy strike down
                   # into the ground front-right; left hand on the shaft f1-10
        'spine_02_M_JNT': {'X': K((0, 0), (.3, -12), (.42, -12), (.5, 30), (.64, 26), (.85, 6), (1, 0)),
                           'Z': K((0, 0), (.3, -18), (.42, -20), (.5, 10), (.7, 5), (1, 0))},
        'spine_03_M_JNT': {'X': K((0, 0), (.3, -6), (.5, 16), (.64, 12), (.85, 2), (1, 0)),
                           'Z': K((0, 0), (.3, -8), (.5, 6), (1, 0))},
        'head_M_JNT': {'X': K((0, 0), (.3, -8), (.5, 10), (.7, 4), (1, 0))},
        'shoulder_R_JNT': {'Y': K((0, 0), (.3, 50), (.42, 52), (.5, 6), (.64, 6), (1, 0)),
                           'X': K((0, 0), (.42, 0), (.5, 26), (.64, 24), (.85, 4), (1, 0))},
        'wrist_R_JNT': {'X': K((0, 0), (.25, -34), (.42, -40), (.5, 0), (1, 0))},
        'aim': K((0, 0), (.42, 0), (.5, 1), (.64, 1), (.72, .75), (.8, .4), (.88, .1), (.92, 0), (1, 0)),  # even release f9-f12
        'aim_dir': (-0.45, -0.6, -0.66),    # crystal end down into the ground front-right at the hit
        'aim2': K((0, 0), (.14, .5), (.28, 1), (.42, 1), (.5, 0), (1, 0)),
        'aim2_dir': (-0.75, 0.35, 0.55),    # windup: crystal up and back OUTSIDE the right shoulder
        'curl': K((0, 0), (.15, 40), (.6, 40), (.8, 0), (1, 0)),
        'grip': K((0, 0), (.1, 1), (.64, 1), (.78, 0), (1, 0)),   # left hand on the shaft (two_hand)
        'ease_in': .14, 'ease_out': (.72, .92), 'end': .92, 'damp': LOW_DAMP,
        'upright': K((0, 1), (.1, 0), (.8, 0), (1, 1)),   # back to the rest hold by f13 (curve time, see 'end')
    },
    'death': {     # convulse (arms out, head snaps back), staff slips and falls flat, knees buckle, crumple
        'head_M_JNT': {'X': K((0, 0), (.1, -26), (.2, 10), (.3, -6), (.45, 0), (1, 0))},
        'spine_03_M_JNT': {'X': K((0, 0), (.1, -10), (.2, 6), (.35, 0), (1, 0))},
        'shoulder_L_JNT': {'Y': K((0, 0), (.1, -26), (.22, -4), (.4, 0), (1, 0))},
        'curl': K((0, 0), (.1, -40), (.3, 20), (1, 30)),
        'drop': True,
    },
}
SPEC['dead'] = {'curl': K((0, 30), (1, 30)), 'drop': True}
SPEC['neutral']['plant'] = K((0, 1), (1, 1))
SPEC['skill1']['plant'] = K((0, 1), (.25, 0), (.8, 0), (.9, 1), (1, 1))
SPEC['skill2']['plant'] = K((0, 1), (.12, 0), (.85, 0), (1, 1))
SPEC['attack1']['plant'] = K((0, 1), (.12, 0), (.85, 0), (1, 1))
SPEC['death']['plant'] = K((0, 1), (.12, 0), (1, 0))
for name in ('death', 'dead'):          # the hold additions fade out into the fall
    SPEC[name]['_hold'] = K((0, 1), (.3, 0), (1, 0)) if name == 'death' else K((0, 0), (1, 0))
# attack1/skill2/skill1 keep the hold at both ends; the left arm hold fades during the big left-arm motion
SPEC['skill2']['_hold'] = K((0, 1), (.3, .6), (.5, 0), (.75, .4), (1, 1))
SPEC['attack1']['_hold'] = K((0, 1), (.14, 0), (.78, 0), (1, 1))
SPEC['skill1']['_hold'] = K((0, 1), (.15, .3), (.6, .3), (.7, 0), (.85, .5), (.9, 1), (1, 1))
DROP_REL, DROP_LAND = .09, .40       # leaves the fist while still upright (the native wrist flings it from f12)
DROP_DIR = Vector((-0.25, 1.0, 0.0))  # falls back and to his right, clear of the corpse (he falls forward to -y)
DROP_BUTT = Vector((-2.0, -1.2, 0.34))  # butt beside his right foot; lowest shaft vertex ~0.2 above the floor

def ev(keys, u):
    if u <= keys[0][0]:
        return keys[0][1]
    for (u0, v0), (u1, v1) in zip(keys, keys[1:]):
        if u <= u1:
            t = (u - u0) / (u1 - u0)
            t = t * t * (3 - 2 * t)
            return v0 + (v1 - v0) * t
    return keys[-1][1]


AX = {'X': 'X', 'Y': 'Y', 'Z': 'Z'}


def world_rot(axes, u, scale=1.0):
    R = Matrix.Identity(3)
    for ax in ('Z', 'Y', 'X'):
        if ax in axes:
            d = ev(axes[ax], u) if isinstance(axes[ax], list) else axes[ax]
            R = Matrix.Rotation(math.radians(d * scale), 3, ax) @ R
    return R


def set_world(pb, R3):
    M = pb.matrix.copy()
    h = M.translation.copy()
    s0 = pb.scale.copy()      # keep the clip's scale: the matrix setter wrote 0 into fingertip bones
    pb.matrix = Matrix.Translation(h) @ R3.to_4x4() @ Matrix.Translation(-h) @ M
    pb.scale = s0
    bpy.context.view_layer.update()


def depth(n):
    b, d = rig.data.bones[n], 0
    while b.parent:
        b, d = b.parent, d + 1
    return d


rest_up = None


def staff_local_axis():
    b = rig.data.bones['staff_M_JNT1']
    return (b.matrix_local.to_3x3().inverted() @ Vector((0, 0, 1))).normalized()


SHAFT = staff_local_axis()
BUTL = rig.data.bones['staff_M_JNT1'].matrix_local.inverted() @ Vector((-1.456, -0.559, 0.0))


def knuckle_axis():
    pbs = rig.pose.bones
    a = (pbs['hand_index_01_L_JNT'].head - pbs['hand_pinky_01_L_JNT'].head).normalized()
    palm = pbs['hand_thumb_01_L_JNT'].head - pbs['hand_middle_01_L_JNT'].head
    return a, palm


def curl_finger(pb, deg):
    a, palm = knuckle_axis()
    tip = pb.tail - pb.head
    R = Matrix.Rotation(math.radians(deg), 3, a)
    if (R @ tip - tip).dot(palm) < 0:
        R = Matrix.Rotation(math.radians(-deg), 3, a)
    set_world(pb, R)


GRIP_SPACING, GRIP_POLE = 1.3, Vector((1.0, 0.4, -1.2))   # off hand 1.3 toward the butt; elbow out-left and down


def ik2(sh, el, wr, T, pole, w):
    """2-bone IK of sh/el putting wr's head on T, elbow toward pole (world offset), slerped in by w."""
    q0 = (sh.rotation_quaternion.copy(), el.rotation_quaternion.copy())
    S, E, W = sh.head.copy(), el.head.copy(), wr.head.copy()
    l1, l2 = (E - S).length, (W - E).length
    d = min((T - S).length, l1 + l2 - 1e-3)
    dr = (T - S).normalized()
    pv = (pole - dr * pole.dot(dr)).normalized()
    a = (l1 * l1 - l2 * l2 + d * d) / (2 * d)
    E2 = S + dr * a + pv * math.sqrt(max(l1 * l1 - a * a, 0.0))
    set_world(sh, (E - S).rotation_difference(E2 - S).to_matrix())
    E2, W2 = el.head.copy(), wr.head.copy()
    set_world(el, (W2 - E2).rotation_difference(T - E2).to_matrix())
    q1 = (sh.rotation_quaternion.copy(), el.rotation_quaternion.copy())
    for pb, a0, a1 in ((sh, q0[0], q1[0]), (el, q0[1], q1[1])):
        if a0.dot(a1) < 0:
            a1 = -a1
        pb.rotation_quaternion = a0.slerp(a1, w)
    bpy.context.view_layer.update()
    return (wr.head - T).length


def two_hand(w):
    """Off hand (wrist_L) onto the staff axis as carried by staff_M_JNT1 (not wrist_R: the native clips key the staff
    bone on its own), GRIP_SPACING toward the butt from the fist, by a 2-bone IK on shoulder_L/elbow_L, slerped in by w."""
    pbs = rig.pose.bones
    m1 = pbs['staff_M_JNT1'].matrix
    ax = (m1.to_3x3() @ SHAFT).normalized()
    g = m1.translation + ax * (pbs['wrist_R_JNT'].head - m1.translation).dot(ax)
    T = g - ax * GRIP_SPACING
    return ik2(pbs['shoulder_L_JNT'], pbs['elbow_L_JNT'], pbs['wrist_L_JNT'], T, GRIP_POLE, w)


PLANT_POLE = Vector((-1.0, 0.6, -0.4))   # right elbow out, back and down


def plant(w):
    """Lower the fist (world orientation kept) until the staff butt touches the floor: butt beside the right foot."""
    pbs = rig.pose.bones
    wr = pbs['wrist_R_JNT']
    Rw = wr.matrix.to_3x3().copy()
    butt = (pbs['staff_M_JNT1'].matrix @ BUTL).z
    if butt <= 0.04:
        return
    ik2(pbs['shoulder_R_JNT'], pbs['elbow_R_JNT'], wr, wr.head - Vector((0, 0, butt - 0.04)), PLANT_POLE, w)
    M = wr.matrix.copy()
    cur = M.to_3x3()
    q = Quaternion().slerp((Rw @ cur.inverted()).to_quaternion(), w)
    set_world(wr, q.to_matrix())

PRE0 = {}       # clip -> frame-0 (quat, loc) per bone, before the pass (damp reference, 'ref' picks the clip)


def pre(name, spec):
    """Ease and damp passes over the native body, before the hand keys: ease_in pulls the first frames toward frame 0
    (the native cast starts with a one-frame jump), ease_out (u0, u1) blends to the last frame (S1's settle came in one
    frame), bridge (u0, u1) slerps the u0 pose to the u1 pose, damp {bone: k} pulls a bone's local rotation and
    location k of the way to the clip's frame 0 (A1/S2: summoner's cast kicks pelvis and legs back, ballooning the skirt).
    Every bone is re-keyed on whole frames."""
    if not any(k in spec for k in ('ease_in', 'ease_out', 'bridge', 'damp')):
        return
    act = bpy.data.actions[name]
    rig.animation_data.action = act
    rig.animation_data.action_slot = act.slots[0]
    pbs = list(rig.pose.bones)
    frames = []
    for f in range(FR + 1):
        sc.frame_set(f)
        frames.append([(pb.rotation_quaternion.copy(), pb.location.copy()) for pb in pbs])
    PRE0[name] = frames[0]
    out = []
    for f, fr in enumerate(frames):
        u = f / FR
        wi = 1 - ev(K((0, 0), (spec['ease_in'], 1)), u) if 'ease_in' in spec else 0.0
        wo = ev(K((spec['ease_out'][0], 0), (spec['ease_out'][1], 1)), u) if 'ease_out' in spec else 0.0
        row = []
        if 'bridge' in spec:        # native recovery flips the staff in one frame (A1 f10 -> f11): replace it with a slerp
            b0, b1 = spec['bridge']
            if b0 < u <= b1:
                f0, f1 = round(b0 * FR), round(b1 * FR)
                tb = (u - b0) / (b1 - b0)
                tb = tb * tb * (3 - 2 * tb)
                fr = [(qa.slerp(qb if qa.dot(qb) >= 0 else -qb, tb), la.lerp(lb, tb))
                      for (qa, la), (qb, lb) in zip(frames[f0], frames[f1])]
        for i, (q, l) in enumerate(fr):
            for w, (q2, l2) in ((wi, frames[0][i]), (wo, frames[-1][i])):
                if w > 0:
                    if q.dot(q2) < 0:
                        q2 = -q2
                    q, l = q.slerp(q2, w), l.lerp(l2, w)
            k = spec.get('damp', {}).get(pbs[i].name, 0)
            if k:
                q0, l0 = PRE0[spec.get('ref', name)][i]   # toward the (ref) clip's frame 0; bind rest is far from it
                q = q.slerp(q0 if q.dot(q0) >= 0 else -q0, k)
                l = l.lerp(l0, k)
            row.append((q, l))
        out.append(row)
    for i, pb in enumerate(pbs):
        for p in ('rotation_quaternion', 'location'):
            dp = 'pose.bones["%s"].%s' % (pb.name, p)
            for fc in [fc for fc in act.fcurves if fc.data_path == dp]:
                act.fcurves.remove(fc)
        prev = None
        for f in range(FR + 1):
            q, l = out[f][i]
            if prev is not None and q.dot(prev) < 0:
                q = -q
            prev = q
            pb.rotation_quaternion, pb.location = q, l
            pb.keyframe_insert('rotation_quaternion', frame=f, group=pb.name)
            pb.keyframe_insert('location', frame=f, group=pb.name)
    print('keys %s: ease/damp pass over %d bones' % (name, len(pbs)))


LPOLE = Vector((0.8, 0.2, -1.0))     # left elbow out and down


def lhand(kind, w):
    """Left hand IK target. chest: in front of the right chest (S1's inward fold). palm: shoved forward beside the
    crystal, a hand's width to his left of the staff (S2's release)."""
    pbs = rig.pose.bones
    if kind == 'chest':
        T = pbs['spine_03_M_JNT'].head + Vector((-0.45, -0.6, 0.35))
    else:
        m1 = pbs['staff_M_JNT1'].matrix
        ax = (m1.to_3x3() @ SHAFT).normalized()
        g = m1.translation + ax * (pbs['wrist_R_JNT'].head - m1.translation).dot(ax)
        T = g + ax * 1.5 + Vector((0.55, 0.0, 0.1))
    ik2(pbs['shoulder_L_JNT'], pbs['elbow_L_JNT'], pbs['wrist_L_JNT'], T, LPOLE, w)


DROPW = {}


def process(name, spec):
    act = bpy.data.actions[name]
    ad = rig.animation_data
    ad.action = act
    ad.action_slot = act.slots[0]
    act.use_fake_user = True
    rig.data.pose_position = 'POSE'
    bones = {b for b in spec if b in rig.pose.bones} | set(HOLD) | set(REST)
    if 'curl' in spec:
        bones |= set(L_FING)
    if 'upright' in spec or 'aim' in spec or any('wrist_R' in b for b in spec):
        bones.add('wrist_R_JNT')
    bones |= {'staff_M_JNT1', 'wrist_R_JNT'}     # held rigid at its bind under wrist_R (the native clips key it ~90 deg off)
    if 'plant' in spec:
        bones |= {'shoulder_R_JNT', 'elbow_R_JNT', 'wrist_R_JNT'}
    if 'lhand' in spec:
        bones |= {'shoulder_L_JNT', 'elbow_L_JNT', 'wrist_L_JNT'}
    order = sorted(bones, key=depth)
    out = {b: [] for b in order}
    hold = spec.get('_hold', K((0, 1), (1, 1)))
    worst = (0.0, 0)
    for f in range(FR + 1):
        u = f / FR
        if 'end' in spec and u > .64:   # the last game frame samples u = 13/14: curves finish at spec['end'], not 1.0
            u = min(1.0, .64 + (u - .64) * (1 - .64) / (spec['end'] - .64))
        sc.frame_set(f)
        m1 = rig.pose.bones['staff_M_JNT1']
        Rn = m1.matrix.to_3x3().copy()          # the native staff orientation in the world
        m1.rotation_quaternion, m1.location, m1.scale = Quaternion(), Vector(), (1, 1, 1)
        for r in REST:
            rp = rig.pose.bones[r]
            rp.rotation_quaternion, rp.location, rp.scale = Quaternion(), Vector(), (1, 1, 1)
        bpy.context.view_layer.update()
        # turn the fist so the staff, now at its bind in the fist, keeps the native world orientation
        set_world(rig.pose.bones['wrist_R_JNT'], Rn @ m1.matrix.to_3x3().inverted())
        hk = ev(hold, u)
        for b in order:
            pb = rig.pose.bones[b]
            if b in REST:
                pass
            elif b in L_FING:
                curl_finger(pb, CURL_HOLD * hk + ev(spec['curl'], u))
            elif b == 'staff_M_JNT1':
                pass
            else:
                axes = spec.get(b, {})
                R = world_rot(HOLD.get(b, {}), u, hk) if b in HOLD else Matrix.Identity(3)
                if axes:
                    R = world_rot(axes, u) @ R
                set_world(pb, R)
                for key, tgt in (('upright', (0, 0, 1)), ('aim2', spec.get('aim2_dir')), ('aim', spec.get('aim_dir'))):
                    if b == 'wrist_R_JNT' and key in spec and ev(spec[key], u) > 0:
                        m1 = rig.pose.bones['staff_M_JNT1'].matrix
                        a = (m1.to_3x3() @ SHAFT).normalized()
                        q = a.rotation_difference(Vector(tgt).normalized())
                        set_world(pb, Quaternion().slerp(q, ev(spec[key], u)).to_matrix())
            if b == 'staff_M_JNT1' and spec.get('drop'):
                W = drop_world(name, u, pb.matrix.copy())
                if W is not None:
                    pb.matrix = W
                    pb.scale = (1, 1, 1)
                    bpy.context.view_layer.update()
            out[b].append((pb.rotation_quaternion.copy(), pb.location.copy()))
        if 'plant' in spec and ev(spec['plant'], u) > 0:
            plant(ev(spec['plant'], u))
            for b in ('shoulder_R_JNT', 'elbow_R_JNT', 'wrist_R_JNT'):
                pb = rig.pose.bones[b]
                out[b][-1] = (pb.rotation_quaternion.copy(), pb.location.copy())
        if 'lhand' in spec and ev(spec['lhand'], u) > 0:
            lhand(spec['lhand_to'], ev(spec['lhand'], u))
            for b in ('shoulder_L_JNT', 'elbow_L_JNT', 'wrist_L_JNT'):
                pb = rig.pose.bones[b]
                out[b][-1] = (pb.rotation_quaternion.copy(), pb.location.copy())
        if 'grip' in spec and ev(spec['grip'], u) > 0:
            miss = two_hand(ev(spec['grip'], u))
            if ev(spec['grip'], u) >= 1:
                worst = max(worst, (miss, f))
                MISS.append((f, round(miss, 2)))
            for b in ('shoulder_L_JNT', 'elbow_L_JNT', 'wrist_L_JNT') + tuple(L_FING):
                if b in out:
                    pb = rig.pose.bones[b]
                    out[b][-1] = (pb.rotation_quaternion.copy(), pb.location.copy())
    for b, vals in out.items():
        for p in ('rotation_quaternion', 'location'):
            dp = 'pose.bones["%s"].%s' % (b, p)
            for fc in [fc for fc in act.fcurves if fc.data_path == dp]:
                act.fcurves.remove(fc)
        pb = rig.pose.bones[b]
        prev = None
        for f, (q, l) in enumerate(vals):
            if prev is not None and q.dot(prev) < 0:
                q = -q
            prev = q
            pb.rotation_quaternion = q
            pb.location = l
            pb.keyframe_insert('rotation_quaternion', frame=f, group=b)
            pb.keyframe_insert('location', frame=f, group=b)
    print('keys %s: %d bones re-keyed on %d whole frames%s' % (name, len(out), FR + 1,
          ', off hand worst miss %.3f at frame %d' % worst if 'grip' in spec else ''))


DROP = {}


def drop_world(name, u, held):
    """The staff's world matrix in death/dead, or None while it is still in the fist. At DROP_REL it leaves the fist
    and pivots on its butt (on the floor beside the right foot), falling with gravity's ease-in to lie flat along
    DROP_DIR at DROP_LAND, crystal cage resting on the floor (never below it)."""
    if name == 'death' and u < DROP_REL:
        DROP['held'] = held
        return None
    if 'q' not in DROP:
        S = DROP['held']
        _, _, tipL, butL, cage = body_staff_sets()
        B = S @ butL
        A = (S.to_3x3() @ SHAFT).normalized()
        L = (S @ tipL - B).length
        D = DROP_DIR.normalized()
        D = (D * math.sqrt(max(1 - ((cage + 0.24 - 0.34) / L) ** 2, 0.5)) + Vector((0, 0, (cage + 0.24 - 0.34) / L))).normalized()
        DROP.update(S=S, B=B, Bf=DROP_BUTT, q=A.rotation_difference(D))
    t = 1.0 if name == 'dead' else min(max((u - DROP_REL) / (DROP_LAND - DROP_REL), 0.0), 1.0)
    t = t * t
    q = Quaternion().slerp(DROP['q'], t)
    B = DROP['B'].lerp(DROP['Bf'], t)
    W = Matrix.Translation(B) @ q.to_matrix().to_4x4() @ Matrix.Translation(-DROP['B']) @ DROP['S']
    DROPW[(name, round(u * FR))] = W
    return W


def body_staff_sets():
    body = bpy.data.objects['body']
    mi = [i for i, m in enumerate(body.data.materials) if m.name == 'zhar_staff'][0]
    st = sorted({v for p in body.data.polygons if p.material_index == mi for v in p.vertices})
    rest = [body.data.vertices[i].co for i in st]
    zs = sorted(c.z for c in rest)
    hi, lo = zs[int(len(zs) * .98)], zs[int(len(zs) * .02)]
    tip = sum((c for c in rest if c.z >= hi), Vector()) / sum(1 for c in rest if c.z >= hi)
    but = sum((c for c in rest if c.z <= lo), Vector()) / sum(1 for c in rest if c.z <= lo)
    cage = max(((c - tip).xy.length for c in rest if c.z > hi - 0.9), default=0.4)
    inv = rig.data.bones['staff_M_JNT1'].matrix_local.inverted()
    return body, set(st), inv @ tip, inv @ but, cage


def ground(name):
    """Death/dead: lift the root so the body's lowest vertices (staff excluded, 0.3rd percentile) stay on the floor, lifting root's children (the engine drops root translation)
    (Zhar's hood, pads and robe are bulkier than summoner's, whose skeleton lies at the same height); then lay the
    fallen staff (drop_world) back at its world place on the floor."""
    import numpy as np
    act = bpy.data.actions[name]
    rig.animation_data.action = act
    rig.animation_data.action_slot = act.slots[0]
    body, st, tipL, butL, cage = body_staff_sets()
    keep = np.array([i not in st for i in range(len(body.data.vertices))])
    lift = []
    for f in range(FR + 1):
        sc.frame_set(f)
        dg = bpy.context.evaluated_depsgraph_get()
        me = body.evaluated_get(dg).to_mesh()
        z = np.array([v.co.z for v in me.vertices])[keep]
        body.evaluated_get(dg).to_mesh_clear()
        lift.append(max(0.0, -float(np.percentile(z, 0.3))))
    raw = np.array(lift)
    sm = np.convolve(np.pad(raw, 3, mode='edge'), np.ones(7) / 7, mode='valid')
    lift = np.maximum(raw, sm)
    # the engine ignores the root bone's translation (assetkit view gr2.locals_at): lift root's children instead
    kids = [pb.name for pb in rig.pose.bones if pb.parent and pb.parent.name == 'root']
    vals = {n: [] for n in kids + ['staff_M_JNT1']}
    for f in range(FR + 1):
        u = f / FR
        sc.frame_set(f)
        for n in kids:
            kb = rig.pose.bones[n]
            s0 = kb.scale.copy()
            kb.matrix = Matrix.Translation((0, 0, float(lift[f]))) @ kb.matrix
            kb.scale = s0
            bpy.context.view_layer.update()
        bpy.context.view_layer.update()
        pb = rig.pose.bones['staff_M_JNT1']
        if (name, f) in DROPW:          # the fallen staff keeps its world place under the lifted root
            pb.matrix = DROPW[(name, f)]
            pb.scale = (1, 1, 1)
            bpy.context.view_layer.update()
        for n in vals:
            vals[n].append((rig.pose.bones[n].rotation_quaternion.copy(), rig.pose.bones[n].location.copy()))
    for n, vs in vals.items():
        for p in ('rotation_quaternion', 'location'):
            dp = 'pose.bones["%s"].%s' % (n, p)
            for fc in [fc for fc in act.fcurves if fc.data_path == dp]:
                act.fcurves.remove(fc)
        pb, prev = rig.pose.bones[n], None
        for f, (q, l) in enumerate(vs):
            if prev is not None and q.dot(prev) < 0:
                q = -q
            prev = q
            pb.rotation_quaternion, pb.location = q, l
            pb.keyframe_insert('rotation_quaternion', frame=f, group=n)
            pb.keyframe_insert('location', frame=f, group=n)
    print('keys %s grounded: root lift max %.2f (frame %d), end %.2f; fallen staff kept on the floor' % (
        name, float(lift.max()), int(lift.argmax()), float(lift[-1])))


MISS = []
for name in ('neutral', 'skill1', 'skill2', 'attack1', 'death', 'dead'):
    pre(name, SPEC[name])
    process(name, SPEC[name])
    if name in ('death', 'dead'):
        ground(name)
keyed = {fc.data_path for a in bpy.data.actions for fc in a.fcurves if fc.data_path.endswith('.scale')}
for pb in rig.pose.bones:
    if 'pose.bones["%s"].scale' % pb.name not in keyed:
        pb.scale = (1, 1, 1)
rig.animation_data.action = bpy.data.actions['neutral']
rig.animation_data.action_slot = bpy.data.actions['neutral'].slots[0]
bpy.ops.wm.save_mainfile()
print('keys saved; off-hand misses', MISS[::4])
