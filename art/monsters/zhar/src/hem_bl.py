# Skirt hem weights: Laplacian-smooth the spine_01 / hip / knee mix on the robe below the knees, so neighbouring hem
# vertices follow the same blend of bones, and hand spine_01's share below the hips to the hips. Fidelity weights
# left neighbours with very different mixes (spine_01 0.78 beside 0.18), which tore the hem into slabs when the death clip lays him down (round 3 review, DT f13-17).
# Usage: blender -b master.blend -P src/hem_bl.py -- <out.blend> [passes]
import bpy, sys, numpy as np

args = sys.argv[sys.argv.index('--') + 1:]
out, passes = args[0], int(args[1]) if len(args) > 1 else 40
body = bpy.data.objects['body']
me = body.data
BONES = ['spine_01_M_JNT', 'hip_L_JNT', 'hip_R_JNT', 'knee_L_JNT', 'knee_R_JNT']
gi = [body.vertex_groups[b].index for b in BONES]
n = len(me.vertices)
co = np.array([v.co[:] for v in me.vertices])
body_mat = [i for i, m in enumerate(me.materials) if m.name == 'zhar_body'][0]
onbody = np.zeros(n, bool)
for p in me.polygons:
    if p.material_index == body_mat:
        onbody[list(p.vertices)] = True
W = np.zeros((n, len(BONES)))
for v in me.vertices:
    for g in v.groups:
        if g.group in gi:
            W[v.index, gi.index(g.group)] = g.weight
tot = W.sum(1)
z = co[:, 2]
t = np.clip((2.6 - z) / 0.8, 0, 1)
skirt = onbody & (tot > 0.5)                          # only skirt-dominated verts
fade = t * t * (3 - 2 * t) * skirt                   # smoothing: full below z 1.8, none above 2.6
E = np.array([e.vertices[:] for e in me.edges])
deg = np.bincount(E.ravel(), minlength=n).astype(float)
N = W / np.maximum(tot, 1e-9)[:, None]
# spine_01 bends forward at the waist in death while the legs stay: below the hips its share goes to the hip on the
# vertex's side (full hand-over at z 1.2, none at 3.0)
ts = np.clip((z - 1.2) / 1.8, 0, 1)
keep = ts * ts * (3 - 2 * ts)
give = N[:, 0] * (1 - keep) * skirt
tl = np.clip((co[:, 0] + 0.6) / 1.2, 0, 1)
left = tl * tl * (3 - 2 * tl)
N[:, 0] -= give
N[:, 1] += give * left
N[:, 2] += give * (1 - left)
for _ in range(passes):
    S = np.zeros_like(N)
    np.add.at(S, E[:, 0], N[E[:, 1]])
    np.add.at(S, E[:, 1], N[E[:, 0]])
    avg = S / np.maximum(deg, 1)[:, None]
    N = N + (0.5 * fade)[:, None] * (avg - N)
moved = 0
for i in np.where((fade > 0) | (give > 0))[0]:
    new = N[i] / N[i].sum() * tot[i]
    if np.abs(new - W[i]).max() > 1e-4:
        moved += 1
    for k, g in enumerate(gi):
        if new[k] > 1e-4:
            body.vertex_groups[g].add([int(i)], float(new[k]), 'REPLACE')
        else:
            body.vertex_groups[g].remove([int(i)])
assert np.isfinite(N).all()
print('hem: %d skirt vertices smoothed over %d passes (%s)' % (moved, passes, ', '.join(BONES)))
bpy.ops.wm.save_as_mainfile(filepath=out)
