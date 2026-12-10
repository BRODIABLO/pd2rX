# Far-weight trim AFTER smoothing: `fidelity weights` trims far weights (guard 4) before it smooths (guard 7), so the
# smoothing re-spreads arm weights (sleeve_R, wrist_R) onto the robe the fist touches at bind, and the robe flank
# follows the raised arm. Drops influences more than HOPS bones from each vertex's main bone, renormalises, keeps 4.
# Then N short Laplacian passes (default 6) re-blend a narrow band across seams the trim made hard (the sleeve hem is
# fused to the robe flank: a hard seam tears into slabs), rigid parts (RIGID main bone) kept.
# Blender -b in.blend -P src/hops_bl.py -- <out.blend> [hops] [passes]
import bpy, sys
a = sys.argv[sys.argv.index('--') + 1:]
HOPS = int(a[1]) if len(a) > 1 else 2
rig = bpy.data.objects['rig']; body = bpy.data.objects['body']
par = {b.name: (b.parent.name if b.parent else None) for b in rig.data.bones}


def chain(n):
    out = []
    while n:
        out.append(n); n = par[n]
    return out


def hops(x, y):
    cx, cy = chain(x), chain(y)
    common = next(n for n in cx if n in cy)
    return cx.index(common) + cy.index(common)


gn = {g.index: g.name for g in body.vertex_groups}
trimmed = 0
for v in body.data.vertices:
    gs = [(g.group, g.weight) for g in v.groups if g.weight > 0 and gn[g.group] in par]
    if not gs:
        continue
    main = gn[max(gs, key=lambda t: t[1])[0]]
    keep = [(i, w) for i, w in gs if hops(main, gn[i]) <= HOPS]
    keep = sorted(keep, key=lambda t: -t[1])[:4]
    if len(keep) == len(gs):
        continue
    trimmed += 1
    s = sum(w for _, w in keep)
    for i, _ in gs:
        body.vertex_groups[i].remove([v.index])
    for i, w in keep:
        body.vertex_groups[i].add([v.index], w / s, 'REPLACE')
PASSES = int(a[2]) if len(a) > 2 else 6
RIGID = {'wrist_R_JNT', 'staff_M_JNT1', 'head_M_JNT', 'ankle_L_JNT', 'ankle_R_JNT'}
nv = len(body.data.vertices)
nb = [[] for _ in range(nv)]
for e in body.data.edges:
    i, j = e.vertices
    nb[i].append(j); nb[j].append(i)
W = [{gn[g.group]: g.weight for g in v.groups if g.weight > 0 and gn[g.group] in par} for v in body.data.vertices]
fixed = [not w or max(w, key=w.get) in RIGID for w in W]
for _ in range(PASSES):
    N = []
    for i in range(nv):
        if fixed[i] or not nb[i]:
            N.append(W[i]); continue
        acc = {}
        for j in nb[i]:
            for k, w in W[j].items():
                acc[k] = acc.get(k, 0) + w / len(nb[i])
        m = {k: 0.5 * W[i].get(k, 0) + 0.5 * acc.get(k, 0) for k in set(W[i]) | set(acc)}
        top = sorted(m.items(), key=lambda t: -t[1])[:4]
        s_ = sum(w for _, w in top)
        N.append({k: w / s_ for k, w in top})
    W = N
for v, w in zip(body.data.vertices, W):
    for g in list(v.groups):
        if gn[g.group] in par:
            body.vertex_groups[g.group].remove([v.index])
    for k, x in w.items():
        body.vertex_groups[k].add([v.index], x, 'REPLACE')
print('hops: %d seam smoothing passes' % PASSES)
bpy.ops.wm.save_as_mainfile(filepath=bpy.path.abspath('//') + a[0] if not a[0][1:3] == ':/' else a[0])
print('hops: %d vertices trimmed to bones within %d hops of their main bone' % (trimmed, HOPS))
