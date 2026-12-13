# One texture set's game mesh from high.blend (after Warlord of Blood's reduce.py): the textured high stays as the bake
# source in HIGH; LOD0 gets a solidified, voxel-remeshed, pruned, decimated, xatlas-unwrapped copy.
#   blender -b high.blend -P src/reduce_bl.py -- <set>
import bpy, bmesh, sys, os, math, subprocess, numpy as np
from pathlib import Path
W = Path(__file__).resolve().parents[1]
n = sys.argv[-1]
D = W / 'parts' / n; D.mkdir(parents=True, exist_ok=True)
sc = bpy.context.scene
for o in list(bpy.data.objects):
    if o.name != n: bpy.data.objects.remove(o)
hi = bpy.data.objects[n]
# (triangles, voxel, solidify) in game units; voxels small enough for fingers, ribs, vial gaps and lancet bars
budget, vox, thick = dict(body=(26000, .028, .03), head=(7000, .018, .02), spine=(8000, .02, .03), hands=(5000, .011, .012))[n]

def select(o):
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active = o

def edit(o, f):
    bm = bmesh.new(); bm.from_mesh(o.data); f(bm); bm.to_mesh(o.data); bm.free(); o.data.update()

lo = hi.copy(); lo.data = hi.data.copy(); lo.name = 'low_' + n
col = bpy.data.collections.new('LOD0'); sc.collection.children.link(col); col.objects.link(lo)
for c in list(lo.users_collection):
    if c != col: c.objects.unlink(lo)
lo.data.materials.clear(); select(lo)

def weld(bm):
    bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=1e-5)
    print('SOURCE', n, len(bm.faces), 'open edges', sum(e.is_boundary for e in bm.edges), flush=True)
edit(lo, weld)

def mod(kind, **kw):
    m = lo.modifiers.new(kind, kind)
    for k, v in kw.items(): setattr(m, k, v)
    bpy.ops.object.modifier_apply(modifier=m.name)
mod('SOLIDIFY', thickness=thick, offset=0., use_even_offset=False)
mod('REMESH', mode='VOXEL', voxel_size=vox, adaptivity=0.)

def prune(bm):
    seen = set(); remove = []; sizes = []
    for v in bm.verts:
        if v in seen: continue
        stack = [v]; seen.add(v); comp = []
        while stack:
            p = stack.pop(); comp.append(p)
            for e in p.link_edges:
                q = e.other_vert(p)
                if q not in seen: stack.append(q); seen.add(q)
        sizes.append(len(comp))
        if len(comp) < max(300, len(bm.verts) * .002): remove.extend(comp)
    big = sorted(sizes, reverse=True)
    print('ISLANDS', n, len(sizes), 'kept', big[:8], 'removed', len(sizes) - sum(s >= max(300, len(bm.verts) * .002) for s in sizes),
          'islands /', len(remove), 'verts', flush=True)
    bmesh.ops.delete(bm, geom=remove, context='VERTS')
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
edit(lo, prune)
mod('SMOOTH', factor=.5, iterations=2)
mod('TRIANGULATE')
mod('DECIMATE', ratio=min(1, budget / len(lo.data.polygons)), use_collapse_triangulate=True)

def final(bm):
    print('FINAL', n, len(bm.faces), 'tris', len(bm.verts), 'verts, nonmanifold edges', sum(not e.is_manifold for e in bm.edges), flush=True)
    for e in bm.edges: e.smooth = e.calc_face_angle(0) < math.radians(58)
    for f in bm.faces: f.smooth = True
edit(lo, final)
me = lo.data; mt = bpy.data.materials.new('rathma_' + n); mt.use_nodes = True; me.materials.append(mt)
V = np.array([v.co[:] for v in me.vertices]); F = np.array([p.vertices[:] for p in me.polygons])
np.savez(D / 'low.npz', v=V, f=F)
subprocess.run([os.environ['XATLAS_PYTHON'],
                str(Path(os.environ['PYTHONPATH']) / 'examples/monster_author/leoric/remake/xatlas_run.py'),
                str(D / 'low.npz'), str(D / 'uv.npz'), '2048'], check=True)
uv = np.load(D / 'uv.npz')['uv'].reshape(-1, 2)
assert np.isfinite(uv).all() and uv.min() >= 0 and uv.max() <= 1
while me.uv_layers: me.uv_layers.remove(me.uv_layers[0])
me.uv_layers.new(name='UVMap').data.foreach_set('uv', uv.ravel())
hc = bpy.data.collections.new('HIGH'); sc.collection.children.link(hc)
for c in list(hi.users_collection): c.objects.unlink(hi)
hc.objects.link(hi); hi.hide_render = True
bpy.ops.wm.save_as_mainfile(filepath=str(D / 'part.blend'))
