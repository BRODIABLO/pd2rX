import bpy,sys,bmesh,numpy as np,subprocess,os
from pathlib import Path
W=Path(__file__).resolve().parents[1];n=sys.argv[-1];sc=bpy.context.scene
for o in list(bpy.data.objects):
 if o.name!=n:bpy.data.objects.remove(o)
hi=bpy.data.objects[n];D=W/'parts'/n;D.mkdir(exist_ok=True)
a=np.load(W/'high'/(n+'_skin.npz'));me=bpy.data.meshes.new(n);me.from_pydata(a['v'].tolist(),[],a['f'].tolist());me.update()
lo=bpy.data.objects.new('low_'+n,me);col=bpy.data.collections.new('LOD0');sc.collection.children.link(col);col.objects.link(lo)
bpy.ops.object.select_all(action='DESELECT');lo.select_set(True);bpy.context.view_layer.objects.active=lo
def mod(kind,**kw):
 m=lo.modifiers.new(kind,kind)
 for k,v in kw.items():setattr(m,k,v)
 bpy.ops.object.modifier_apply(modifier=m.name)
mod('SMOOTH',factor=.56,iterations=3)
if n=='figure':
 vg=lo.vertex_groups.new(name='detail');p=a['v'];vg.add(list(range(len(p))),1.,'REPLACE');vg.add(np.where((p[:,2]>10.2)|(np.abs(p[:,0])>2.36))[0].tolist(),.32,'REPLACE')
mod('DECIMATE',vertex_group='detail',vertex_group_factor=1.8,ratio=(38000 if n=='figure' else 8600)/len(me.polygons),use_collapse_triangulate=True)
assert len(me.polygons)<50000;bm=bmesh.new();bm.from_mesh(me);bmesh.ops.recalc_face_normals(bm,faces=bm.faces[:])
for f in bm.faces:f.smooth=True
print('TOPO',len(bm.faces),sum(not e.is_manifold for e in bm.edges),bm.calc_volume(signed=True),flush=True)
bm.to_mesh(me);bm.free()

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
