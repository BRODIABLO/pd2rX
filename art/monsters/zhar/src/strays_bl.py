# Stray arm weights: vertices whose main bone is a hand/finger bone but lie farther than 0.35 from the hand (wrist to that
# finger's tip; 0.5 from the bone for wrist and elbow) are robe, chain or seal geometry auto-weighted to a hand (80 vertices on the right flank rode the LEFT middle
# fingertip and stretched into a spike when the left arm flings out). Each takes the weights of its nearest vertex
# whose main bone is not an arm bone. Zhar only. Blender -b in.blend -P src/strays_bl.py -- <out.blend>
import bpy, sys, mathutils
from mathutils.kdtree import KDTree
out = sys.argv[sys.argv.index('--') + 1]
rig = bpy.data.objects['rig']; body = bpy.data.objects['body']
gn = {g.index: g.name for g in body.vertex_groups}
ARM = ('shoulder_', 'elbow_', 'wrist_', 'hand_', 'sleeve', 'clavicle_', 'pauldron', 'staff_')


def main(v):
    return gn[max(v.groups, key=lambda g: g.weight).group] if v.groups else ''


def dist(co, bone):
    b = rig.data.bones[bone]
    p, t = mathutils.geometry.intersect_point_line(co, b.head_local, b.tail_local)
    t = min(max(t, 0.0), 1.0)
    return (co - (b.head_local + (b.tail_local - b.head_local) * t)).length


def hand_dist(co, bone):
    # distance to the whole hand: wrist head to this finger's tip (finger bones are short; real finger vertices sit
    # well off a single phalanx bone)
    side = bone.split('_')[-2]
    w = rig.data.bones['wrist_%s_JNT' % side].head_local
    tip = rig.data.bones[bone.rsplit('_0', 1)[0] + '_03_%s_JNT' % side].tail_local if '_0' in bone else rig.data.bones[bone].tail_local
    p, t = mathutils.geometry.intersect_point_line(co, w, tip)
    t = min(max(t, 0.0), 1.0)
    return (co - (w + (tip - w) * t)).length


stray = []
for v in body.data.vertices:
    m = main(v)
    if m.startswith('hand_') and hand_dist(v.co, m) > 0.35 or m.startswith(('wrist_', 'elbow_')) and dist(v.co, m) > 0.5:
        stray.append(v.index)
good = [v for v in body.data.vertices if v.groups and not main(v).startswith(ARM)]
kd = KDTree(len(good))
for i, v in enumerate(good):
    kd.insert(v.co, i)
kd.balance()
S = set(stray)
for i in stray:
    v = body.data.vertices[i]
    src = good[kd.find(v.co)[1]]
    w = {g.group: g.weight for g in src.groups}
    for g in list(v.groups):
        body.vertex_groups[g.group].remove([i])
    for k, x in w.items():
        body.vertex_groups[k].add([i], x, 'REPLACE')
bpy.ops.wm.save_as_mainfile(filepath=out)
print('strays: %d hand/arm-weighted vertices far from their bone took their nearest body vertex weights' % len(stray))
