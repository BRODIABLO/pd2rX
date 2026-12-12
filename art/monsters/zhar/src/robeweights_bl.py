# Zhar #3269: skin the robe skirt to the donor's 8 robe chains (robe_01..04 of FT_M, FT_L, L, BK_L, BK_M, BK_R, R, FT_R),
# which had no weights. Hip/knee weights made the lying skirt a stiff bell (it can only fold or stand); on the chains
# it can drape (src/deathfold_bl.py keys them in death). Their native summoner keys pull this wider skirt into a thin
# tube, so every clip's robe chains are re-keyed rigid with the mean of the two hips (what the skirt followed before).
# blender -b zhar.blend -noaudio -P src/robeweights_bl.py (saves in place; run once, before deathfold_bl.py)
import math
import bpy
import numpy as np

rig, body = bpy.data.objects['rig'], bpy.data.objects['body']
me = body.data
CHAINS = ['FT_M', 'FT_L', 'L', 'BK_L', 'BK_M', 'BK_R', 'R', 'FT_R']
WAIST = (3.9, 3.3)            # blend from the old weights (above) to the chains (below)
SKIRT = ('hip', 'knee', 'ankle', 'ball')   # bones the skirt was skinned to
FOOT_R = 0.35                 # boots: within this of the ankle/ball bones they keep their weights

bones = rig.data.bones
centre = np.mean([bones['robe_01_%s_JNT' % c].head_local.xy[:] for c in CHAINS], axis=0)
ang = np.array([math.atan2(*(np.array(bones['robe_02_%s_JNT' % c].head_local.xy[:]) - centre)[::-1]) for c in CHAINS])
zs = [bones['robe_01_FT_M_JNT'].head_local.z] + [bones['robe_0%d_FT_M_JNT' % k].tail_local.z for k in range(1, 5)]
mid = [(a + b) / 2 for a, b in zip(zs, zs[1:])]       # segment centres, top down


def seg_weights(z):
    """[(segment 1..4, w)] along a chain: linear between neighbouring segment centres."""
    if z >= mid[0]:
        return [(1, 1.0)]
    for i in range(3):
        if z >= mid[i + 1]:
            t = (mid[i] - z) / (mid[i] - mid[i + 1])
            return [(i + 1, 1 - t), (i + 2, t)]
    return [(4, 1.0)]


def chain_weights(x, y):
    """[(chain, w)]: the two chains whose angles bracket the vertex's angle about the skirt centre."""
    a = math.atan2(y - centre[1], x - centre[0])
    order = np.argsort(ang)
    sa = ang[order]
    for j in range(len(sa)):
        a0, a1 = sa[j], sa[(j + 1) % len(sa)] + (2 * math.pi if j == len(sa) - 1 else 0)
        aa = a if a >= a0 else a + 2 * math.pi
        if a0 <= aa <= a1:
            t = (aa - a0) / (a1 - a0)
            return [(CHAINS[order[j]], 1 - t), (CHAINS[order[(j + 1) % len(sa)]], t)]
    raise AssertionError('angle not bracketed')


def near_foot(co):
    best = 9.0
    for s in 'LR':
        for a, b in (('ankle', 'ball'),):
            p, q = bones['%s_%s_JNT' % (a, s)].head_local, bones['%s_%s_JNT' % (b, s)].tail_local
            d = q - p
            t = max(0.0, min(1.0, (co - p).dot(d) / d.length_squared))
            best = min(best, (co - (p + d * t)).length)
    return best < FOOT_R


staff = [i for i, m in enumerate(me.materials) if m.name == 'zhar_staff'][0]
sv = {v for p in me.polygons if p.material_index == staff for v in p.vertices}
names = {g.index: g.name for g in body.vertex_groups}
for c in CHAINS:
    for k in range(1, 5):
        n = 'robe_0%d_%s_JNT' % (k, c)
        if n not in body.vertex_groups:
            body.vertex_groups.new(name=n)
groups = {g.name: g for g in body.vertex_groups}
assert abs(sum(w for _, w in chain_weights(0.3, -1.0)) - 1) < 1e-6 and seg_weights(5)[0] == (1, 1.0)
moved = 0
for v in me.vertices:
    if v.index in sv or v.co.z >= WAIST[0]:
        continue
    old = {names[g.group]: g.weight for g in v.groups if g.weight > 0}
    if not old or max(old, key=old.get).split('_')[0] not in SKIRT or near_foot(v.co):
        continue
    a = min(1.0, (WAIST[0] - v.co.z) / (WAIST[0] - WAIST[1]))
    new = {n: w * (1 - a) for n, w in old.items()}
    for c, wc in chain_weights(v.co.x, v.co.y):
        for k, wk in seg_weights(v.co.z):
            n = 'robe_0%d_%s_JNT' % (k, c)
            new[n] = new.get(n, 0) + a * wc * wk
    top = sorted(new.items(), key=lambda kv: -kv[1])[:4]          # the export keeps 4 influences
    s = sum(w for _, w in top)
    for n in old:
        groups[n].remove([v.index])
    for n, w in top:
        groups[n].add([v.index], w / s, 'REPLACE')
    moved += 1
from mathutils import Matrix
ROBE = ['robe_0%d_%s_JNT' % (k, c) for k in range(1, 5) for c in CHAINS]     # parents before children


def hips_deform():
    """Armature-space deformation of the mean of the hips (rotation slerped halfway, translation averaged)."""
    D = [P[n].matrix @ bones[n].matrix_local.inverted() for n in ('hip_L_JNT', 'hip_R_JNT')]
    q = D[0].to_quaternion().slerp(D[1].to_quaternion(), 0.5)
    return Matrix.Translation((D[0].translation + D[1].translation) / 2) @ q.to_matrix().to_4x4()


P = rig.pose.bones
for act in bpy.data.actions:
    for fc in [fc for fc in act.fcurves if fc.data_path.startswith('pose.bones["robe_')]:
        act.fcurves.remove(fc)
    rig.animation_data.action = act
    rig.animation_data.action_slot = act.slots[0]
    for f in range(int(act.frame_range[0]), int(act.frame_range[1]) + 1):
        bpy.context.scene.frame_set(f)
        D = hips_deform()
        for n in ROBE:
            P[n].matrix = D @ bones[n].matrix_local
            bpy.context.view_layer.update()
            P[n].keyframe_insert('rotation_quaternion', frame=f, group=n)
            P[n].keyframe_insert('location', frame=f, group=n)
rig.animation_data.action = bpy.data.actions['neutral']
rig.animation_data.action_slot = bpy.data.actions['neutral'].slots[0]
bpy.ops.wm.save_mainfile()
print('robeweights: %d skirt vertices on the robe chains' % moved)
