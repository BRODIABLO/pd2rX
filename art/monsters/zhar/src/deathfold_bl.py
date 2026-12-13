# Zhar #3269: death without the paper fold. blender -b zhar.blend -noaudio -P src/deathfold_bl.py (saves in place)
# Cause: the summoner death ends knelt on the heels and doubled over (knees ~166, hips ~150 deg), and the robe skirt is
# skinned only to hip/knee bones, so it folds through itself from the midpoint on. Here the legs buckle (knees <= ~50)
# then the body topples forward with an ease-in, lands prone with the sleeves and skirt settling against
# the floor. Re-key pelvis, spine, legs, arms and robe, preserving the released staff in world space.
# Hold the head from frame 80 (it snapped 124 -> 177 deg).
# dead becomes death's last frame, so DT ends on DD.
import bpy, math
import numpy as np
from mathutils import Matrix, Vector

rig, body, sc = bpy.data.objects['rig'], bpy.data.objects['body'], bpy.context.scene
P, FR = rig.pose.bones, 100
PEL, SP1 = 'root_main_00_M_JNT', 'spine_01_M_JNT'
LEGS = {s: ('hip_%s_JNT' % s, 'knee_%s_JNT' % s, 'ankle_%s_JNT' % s) for s in 'LR'}
HEAD = ['neck_01_M_JNT', 'neck_02_M_JNT', 'head_M_JNT', 'jaw_M_JNT']
HEAD_HOLD, RELEASE = 80, 9          # frame the head is held from; staff leaves the fist at u .09 (keys_bl DROP_REL)


def ev(keys, u):
    """Piecewise curve over u: smoothstep between keys; a key tagged 'g' eases in (gravity) on the segment before it."""
    if u <= keys[0][0]:
        return keys[0][1]
    for k0, k1 in zip(keys, keys[1:]):
        if u <= k1[0]:
            t = (u - k0[0]) / (k1[0] - k0[0])
            t = t ** 1.6 if len(k1) > 2 else t * t * (3 - 2 * t)   # 'g': gravity ease-in (falls faster and faster)
            return k0[1] + (k1[1] - k0[1]) * t
    return keys[-1][1]


# lean of the upward segment (deg, + = top ahead of bottom, he faces -y): thigh = knee->hip, shin = ankle->knee
THA, SHA, THB, SHB = 80, 80, 76, 78   # prone: legs angle slightly down toward the ankles
THIGH = [(0, 0), (.18, 0), (.30, -6), (.80, THA, 'g'), (.86, THB), (.94, THA), (1, THA)]
SHIN = [(0, 0), (.18, 4), (.30, 36), (.80, SHA, 'g'), (.86, SHB), (.94, SHA), (1, SHA)]
SIDE = {'L': (0, 2), 'R': (3, -2)}     # (thigh, shin) offsets: the right leg a little more bent
TORSO = [(.30, None), (.80, 97, 'g'), (.86, 93), (.94, 97), (1, 97)]   # torso pitch: clip's until .30, then falls with the legs
FWD = [(0, 0), (.30, 0), (.80, -1.3, 'g'), (1, -1.3)]                  # pelvis moves ahead with the topple
W = [(0, 0), (.06, 0), (.20, 1), (1, 1)]                               # blend from the clip's own legs
LAND = [(0, 0), (.55, 0), (.81, 1), (1, 1)]
CHAINS = ['FT_M', 'FT_L', 'L', 'BK_L', 'BK_M', 'BK_R', 'R', 'FT_R']
# Segment ends at knee, calf, ankle and hem. Support the back over the legs, let the sides pool.
SUPPORT = {
    'FT': (0.21, 0.22, 0.23, 0.23),
    'side': (0.55, 0.43, 0.34, 0.32),
    'BK': (1.24, 1.06, 0.79, 0.73),
    'BK_M': (1.40, 1.21, 0.93, 0.88),
}
ARMS = [joint + '_' + s + '_JNT' for s in 'LR' for joint in ('shoulder', 'elbow')]

def pitch(v):
    return math.degrees(math.atan2(-v.y, v.z))


def rot_about(M, axis_rot, pivot):
    return Matrix.Translation(pivot) @ axis_rot.to_4x4() @ Matrix.Translation(-pivot) @ M


def rx(deg):
    return Matrix.Rotation(math.radians(deg), 3, 'X')


def aim(name, child, target_dir, w):
    """Turn a bone (world, about its head) so its head->child-head direction blends to target_dir by w."""
    pb = P[name]
    cur = (P[child].head - pb.head).normalized()
    d = cur.lerp(target_dir.normalized(), w).normalized()
    pb.matrix = rot_about(pb.matrix, cur.rotation_difference(d).to_matrix(), pb.head.copy())
    bpy.context.view_layer.update()


def seg_dir(lean, lateral):
    a = math.radians(lean)
    return Vector((lateral, math.sin(a), -math.cos(a)))   # top -> bottom of a segment leaning `lean`


def use(name):
    rig.animation_data.action = bpy.data.actions[name]
    rig.animation_data.action_slot = bpy.data.actions[name].slots[0]


# pass 1: the clip as keys_bl.py left it (local bases of every bone, staff world, torso pitch)
use('death')
orig = []
for f in range(FR + 1):
    sc.frame_set(f)
    orig.append({'basis': {pb.name: pb.matrix_basis.copy() for pb in P}, 'staff': P['staff_M_JNT1'].matrix.copy(),
                 'torso': pitch(P['neck_01_M_JNT'].head - P[SP1].head), 'pel': P[PEL].matrix.copy()})
sc.frame_set(0)
lat = {s: [(P[b].head - P[a].head).normalized().x for a, b in zip(LEGS[s], LEGS[s][1:])] for s in 'LR'}   # stance width
pel0 = pitch(orig[0]['pel'].to_3x3().col[1])
ball0 = min(P['ball_%s_JNT' % s].head.z for s in 'LR')
rig.animation_data.action = None

staff = [i for i, m in enumerate(body.data.materials) if m.name == 'zhar_staff'][0]
sv = {v for p in body.data.polygons if p.material_index == staff for v in p.vertices}
keep = np.array([i not in sv for i in range(len(body.data.vertices))])
gname = {g.index: g.name for g in body.vertex_groups}
leg = np.array([max(((g.weight, gname[g.group]) for g in v.groups), default=(0, '-'))[1].split('_')[0] in ('robe', 'knee', 'ankle', 'ball')
                for v in body.data.vertices])   # the skirt (on the robe chains) and boots: grounded by the chains and feet


def pose(f, lift=None):
    """Clip pose of frame f with the new pelvis/spine/legs (and the head hold); lift: ground the body, keep the staff."""
    u = f / FR
    o = orig[f]
    for n, B in o['basis'].items():
        P[n].matrix_basis = B
    if f > HEAD_HOLD:
        for n in HEAD:
            P[n].matrix_basis = orig[HEAD_HOLD]['basis'][n]
    bpy.context.view_layer.update()
    w = ev(W, u)
    at, ash = ev(THIGH, u), ev(SHIN, u)
    T = o['torso'] if u <= .30 else ev([(.30, orig[30]['torso'])] + TORSO[1:], u)
    # pelvis: pitch halfway between thigh and torso, measured from frame 0; moves ahead with the topple
    dP = w * ((at + T) / 2 - (pitch(o['pel'].to_3x3().col[1]) - pel0))
    pb = P[PEL]
    M = rot_about(pb.matrix, rx(dP), pb.head.copy())
    M.translation.y += w * ev(FWD, u)
    if lift is not None:
        M.translation.z += lift
    pb.matrix = M
    bpy.context.view_layer.update()
    tp = pitch(P['neck_01_M_JNT'].head - P[SP1].head)          # torso pitch now; turn it back to T
    P[SP1].matrix = rot_about(P[SP1].matrix, rx(T - tp), P[SP1].head.copy())
    bpy.context.view_layer.update()
    for s, (hip, knee, ankle) in LEGS.items():
        aim(hip, knee, seg_dir(at + SIDE[s][0], lat[s][0]), w)
        aim(knee, ankle, seg_dir(ash + SIDE[s][1], lat[s][1]), w)
    if lift is not None:
        drape(ev(LAND, u))
        rest_arms(ev(LAND, u))
    if lift is not None and f >= RELEASE:
        P['staff_M_JNT1'].matrix = o['staff']
        P['staff_M_JNT1'].scale = (1, 1, 1)
        bpy.context.view_layer.update()


ROBE = ['robe_0%d_%s_JNT' % (k, c) for k in range(1, 5) for c in CHAINS]   # parents before children


def rest_arms(w):
    """Set the elbows out and the cuffs down beside the head after the staff has left the hand."""
    if not w:
        return
    for s, sign in [('R', -1), ('L', 1)]:
        shoulder, elbow, wrist = [joint + '_' + s + '_JNT' for joint in ('shoulder', 'elbow', 'wrist')]
        aim(shoulder, elbow, Vector((sign * .75, -.08, -.56)), w)
        aim(elbow, wrist, Vector((sign * .25, -.80, -.18)), w)

def drape(w):
    """Bend each chain from the hips toward its supported profile, preserving segment lengths."""
    D = [P[n].matrix @ P[n].bone.matrix_local.inverted() for n in ('hip_L_JNT', 'hip_R_JNT')]
    q = D[0].to_quaternion().slerp(D[1].to_quaternion(), 0.5)
    H = Matrix.Translation((D[0].translation + D[1].translation) / 2) @ q.to_matrix().to_4x4()
    for k in range(1, 5):
        level = [P['robe_0%d_%s_JNT' % (k, c)] for c in CHAINS]
        for pb in level:
            up = P[pb.parent.name] if k > 1 else None          # lower segments ride on their parent
            pb.matrix = (up.matrix @ up.bone.matrix_local.inverted() if up else H) @ pb.bone.matrix_local
        bpy.context.view_layer.update()
        for c, pb in zip(CHAINS, level):
            head, L = pb.head.copy(), (pb.tail - pb.head).length
            cur = (pb.tail - pb.head).normalized()
            region = c if c in SUPPORT else c.split('_')[0] if '_' in c else 'side'
            floor = SUPPORT[region][k - 1]
            # Blend from the rigid pose, never a parent's already compressed height.
            rigid = (H @ pb.bone.tail_local).z
            height = max(0.12, rigid + w * (floor - rigid))
            dz = max(-1.0, min(1.0, (height - head.z) / L))
            xy = cur.xy.normalized() * math.sqrt(max(0.0, 1 - dz * dz))
            d = Vector((xy.x, xy.y, dz))
            pb.matrix = rot_about(pb.matrix, cur.rotation_difference(d).to_matrix(), head)
        bpy.context.view_layer.update()


def low_z(mask):
    dg = bpy.context.evaluated_depsgraph_get()
    me = body.evaluated_get(dg).to_mesh()
    z = np.array([v.co.z for v in me.vertices])[mask]
    body.evaluated_get(dg).to_mesh_clear()
    return float(np.percentile(z, 0.3))


# pass 2: ground every frame (0.3rd-percentile body vertex on the floor, boots at ball height; smoothed, never lower)
raw = []
for f in range(FR + 1):
    pose(f)
    feet = min(P['ball_%s_JNT' % s].head.z for s in 'LR') - ball0
    raw.append(max(-low_z(keep & ~leg), -feet))
raw = np.array(raw)
lift = np.maximum(raw, np.convolve(np.pad(raw, 3, mode='edge'), np.ones(7) / 7, mode='valid'))

# pass 3: key the touched bones on whole frames
BONES = [PEL, SP1, 'staff_M_JNT1'] + [b for s in 'LR' for b in LEGS[s][:2]] + HEAD + ROBE + ARMS
keys = {n: [] for n in BONES}
final = None
for f in range(FR + 1):
    pose(f, float(lift[f]))
    for n in BONES:
        keys[n].append((P[n].rotation_quaternion.copy(), P[n].location.copy()))
    if f == FR:
        final = {pb.name: (pb.rotation_quaternion.copy(), pb.location.copy()) for pb in P}


def write(act, frames):
    for n, vs in frames.items():
        for p in ('rotation_quaternion', 'location'):
            for fc in [fc for fc in act.fcurves if fc.data_path == 'pose.bones["%s"].%s' % (n, p)]:
                act.fcurves.remove(fc)
        pb, prev = P[n], None
        for f, (q, l) in vs:
            if prev is not None and q.dot(prev) < 0:
                q = -q
            prev = q
            pb.rotation_quaternion, pb.location = q, l
            pb.keyframe_insert('rotation_quaternion', frame=f, group=n)
            pb.keyframe_insert('location', frame=f, group=n)


use('death')
write(bpy.data.actions['death'], {n: list(enumerate(v)) for n, v in keys.items()})
# Legacy samples its last DT sprite at 22/23 of the clip, before the HD endpoint.
# Hold every track there, including the untouched donor tracks that still drift after the bounce.
for curve in bpy.data.actions['death'].fcurves:
    end = curve.evaluate(FR)
    points = curve.keyframe_points
    while points and points[-1].co.x >= 95:
        points.remove(points[-1], fast=True)
    points.insert(95, end).interpolation = 'CONSTANT'
    points.insert(FR, end)
    curve.update()
use('dead')
write(bpy.data.actions['dead'], {n: [(0, v), (FR, v)] for n, v in final.items()})
use('neutral')
for pb in P:
    pb.matrix_basis = Matrix()
bpy.ops.wm.save_mainfile()
print('deathfold: lift %.2f..%.2f, end %.2f' % (lift.min(), lift.max(), lift[-1]))
