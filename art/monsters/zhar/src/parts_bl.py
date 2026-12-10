# Rigid parts for Zhar after the weight passes (look review r3):
# - staff: every zhar_staff vertex on staff_M_JNT1 at weight 1 (89 grip vertices had followed wrist_R, so the shaft
#   kinked into ribbons when the staff left the hand in death); body vertices lose any staff_M_JNT1 weight to wrist_R.
# - shoulderpads: the pad vertices were mainly on shoulder_twist_01_L/R (upper arm), so each pad followed its arm and the
#   right one went flat whenever the arm held the staff out (owner rule: both pads raised and even). Pad vertices (body
#   set, outboard |x| > X0, above the shoulder line) move to pauldron_L/R_JNT (a clavicle child, held at rest by
#   src/keys_bl.py), blended over a band below the pad so the sleeve top does not tear.
# Zhar only. Blender -b in.blend -P src/parts_bl.py -- <out.blend>
import bpy, sys
out = sys.argv[sys.argv.index('--') + 1]
body = bpy.data.objects['body']
gn = {g.index: g.name for g in body.vertex_groups}
gi = {g.name: g.index for g in body.vertex_groups}
mat = {}
for p in body.data.polygons:
    for v in p.vertices:
        mat[v] = body.data.materials[p.material_index].name
for name in ('staff_M_JNT1', 'pauldron_L_JNT', 'pauldron_R_JNT', 'wrist_R_JNT'):
    if name not in gi:
        gi[name] = body.vertex_groups.new(name=name).index
        gn[gi[name]] = name

X0, Z0, Z1 = 0.45, 5.30, 5.55      # pad: outboard of the neck, blend from Z0 (sleeve top) to Z1 (pad body)
ARMISH = ('shoulder_', 'clavicle_', 'pauldron', 'spine_03', 'neck_01')


def setw(v, w):
    for g in list(v.groups):
        body.vertex_groups[g.group].remove([v.index])
    s = sum(w.values())
    for k, x in sorted(w.items(), key=lambda t: -t[1])[:4]:
        body.vertex_groups[gi[k]].add([v.index], x / s, 'REPLACE')


n_staff = n_body = 0
pads = {'L': 0, 'R': 0}
for v in body.data.vertices:
    w = {gn[g.group]: g.weight for g in v.groups if g.weight > 0}
    if mat.get(v.index) == 'zhar_staff':
        if w != {'staff_M_JNT1': 1.0}:
            n_staff += 1
        setw(v, {'staff_M_JNT1': 1.0})
        continue
    if 'staff_M_JNT1' in w:
        w['wrist_R_JNT'] = w.get('wrist_R_JNT', 0) + w.pop('staff_M_JNT1')
        n_body += 1
        setw(v, w)
    if mat.get(v.index) != 'zhar_body' or abs(v.co.x) < X0 or v.co.z < Z0 or not w:
        continue
    if not max(w, key=w.get).startswith(ARMISH):
        continue
    side = 'L' if v.co.x > 0 else 'R'
    t = min(max((v.co.z - Z0) / (Z1 - Z0), 0.0), 1.0)
    t = t * t * (3 - 2 * t)
    nw = {k: x * (1 - t) for k, x in w.items()}
    nw['pauldron_%s_JNT' % side] = nw.get('pauldron_%s_JNT' % side, 0) + t
    setw(v, nw)
    pads[side] += 1
bpy.ops.wm.save_as_mainfile(filepath=out)
print('parts: staff %d vertices made rigid, %d body vertices off the staff bone; pad vertices to pauldron L %d, R %d'
      % (n_staff, n_body, pads['L'], pads['R']))
