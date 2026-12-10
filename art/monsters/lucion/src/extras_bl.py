# Lucion only: diablo's spirit arms become the wings, its spirit legs the two side tails. Places those bones on
# rig/extra_parts.json's polylines, skins the vertices it labels to them (two nearest bones, inverse distance), and adds
# the chains to rig/classification.json (roles wing / tail) so clips_bl.py animates them. Run after the rig phase:
# blender -b rig/fit.blend -noaudio -P src/extras_bl.py
import bpy, json, os, numpy as np
from mathutils import Vector
W = os.environ["LUCION_RUN"].rstrip("/") + "/"
X = json.load(open(W + "rig/extra_parts.json"))
PL, LB = X["polylines"], X["labels"]
rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
me = next(o for o in bpy.data.objects if o.type == "MESH" and any(m.type == "ARMATURE" for m in o.modifiers))

def at(pts, f):   # point at fraction f of a polyline's length
    pts = np.asarray(pts, float); c = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
    return np.array([np.interp(f * c[-1], c, pts[:, k]) for k in range(3)])

place = {}   # bone -> (head, tail)
chains = {}
for s in ("L", "R"):
    r = np.asarray(PL["wing_" + s], float); mid = (r[1] + r[2]) / 2
    pre = "%s_Spirit" % s
    place[pre + "Clavicle_Clavicle"] = (r[0], r[1])
    place[pre + "Arm_spirit_shoulder"] = (r[1], mid)
    place[pre + "Arm_spirit_elbow"] = (mid, r[2])
    dig = {k: PL["wing_%s_%s" % (s, k)] for k in ("index", "middle", "ring")}
    mean_dir = np.mean([at(v, 0.15) for v in dig.values()], 0)
    place[pre + "Arm_spirit_wrist"] = (r[2], r[2] + 0.6 * (mean_dir - r[2]))
    fr = [0.06, 0.32, 0.58, 0.82, 1.0]
    for k, v in dig.items():
        for j in range(4):
            place["%s%s_spirit_%s%d" % (pre, k.capitalize(), k, j + 1)] = (at(v, fr[j]), at(v, fr[j + 1]))
    up = np.array([0.15 if s == "L" else -0.15, 0, 0.45])   # the thumb: the claw on the wing knuckle
    for j in range(3):
        place["%sThumb_spirit_thumb%d" % (pre, j + 1)] = (r[2] + up * j / 3, r[2] + up * (j + 1) / 3)
    t = PL["stail_" + s]; fr = [0, 0.18, 0.36, 0.54, 0.7, 0.85, 1.0]
    tb = ["Leg_spirit_thigh", "Leg_spirit_knee", "Leg_spirit_ankle", "Leg_spirit_ball", "ToeB_spirit_toeB1", "ToeB_spirit_toeB2"]
    for j, b in enumerate(tb):
        place[pre + b] = (at(t, fr[j]), at(t, fr[j + 1]))
    wb = [pre + "Clavicle_Clavicle", pre + "Arm_spirit_shoulder", pre + "Arm_spirit_elbow", pre + "Arm_spirit_wrist"] + \
         ["%s%s_spirit_%s%d" % (pre, k.capitalize(), k, j + 1) for k in ("index", "middle", "ring") for j in range(4)]
    chains["wing_" + s] = (wb, [i for k in LB if k.startswith("wing_" + s) for i in LB[k]])
    chains["tail_" + s] = ([pre + b for b in tb], LB["stail_" + s])

bpy.context.view_layer.objects.active = rig
bpy.ops.object.mode_set(mode="EDIT")
eb = rig.data.edit_bones; inv = rig.matrix_world.inverted()
for n, (h, t) in place.items():
    b = eb[n]; b.use_connect = False
    b.head, b.tail = inv @ Vector(h), inv @ Vector(t)
bpy.ops.object.mode_set(mode="OBJECT")

def seg_d(P, a, b):
    ab = b - a; t = np.clip(((P - a) @ ab) / max(ab @ ab, 1e-12), 0, 1)
    return np.linalg.norm(P - (a + t[:, None] * ab), axis=1)

mw = np.array(me.matrix_world); co = np.array([v.co[:] + (1,) for v in me.data.vertices]) @ mw.T
co = co[:, :3]
total = 0
for cid, (bones, ids) in chains.items():
    ids = np.array(sorted(set(ids)))
    D = np.stack([seg_d(co[ids], np.asarray(place[b][0]), np.asarray(place[b][1])) for b in bones], 1)
    for g in me.vertex_groups:
        g.remove(ids.tolist())
    for b in bones:
        if b not in me.vertex_groups:
            me.vertex_groups.new(name=b)
    o = np.argsort(D, 1)[:, :2]
    for r, vi in enumerate(ids):
        d = D[r, o[r]]; w = 1 / (d + 0.02) ** 4; w /= w.sum()
        for k in range(2):
            if w[k] > 0.01:
                me.vertex_groups[bones[o[r, k]]].add([int(vi)], float(w[k]), "REPLACE")
    total += len(ids)
bpy.ops.wm.save_mainfile()

c = json.load(open(W + "rig/classification.json"))
c["chains"] = [ch for ch in c["chains"] if ch["id"] not in chains]
for cid, (bones, _) in chains.items():
    role, side = cid.split("_")
    c["chains"].append({"id": cid, "role": role, "side": side, "root": bones[0], "bones": bones})
    for b in bones:
        c["bones"][b].update({"role": role, "chain": cid, "follows": cid, "weighted": True})
c["chains"].sort(key=lambda ch: ch["id"])
json.dump(c, open(W + "rig/classification.json", "w"), indent=1)
print("EXTRAS bones", len(place), "verts", total, "chains", sorted(chains))
