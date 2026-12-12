import os,sys,subprocess,bmesh,math
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from views import *
n=sys.argv[-1]
D=W/'parts'/n; D.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
sc=bpy.context.scene
hi=read(n)
def apply(o):
    select(o);bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
def group(o,s):
    c=bpy.data.collections.new(s);sc.collection.children.link(c)
    for old in list(o.users_collection):old.objects.unlink(o)
    c.objects.link(o)
def edit(o,func):
    bm=bmesh.new();bm.from_mesh(o.data);func(bm);bm.to_mesh(o.data);bm.free();o.data.update()
def cut(bm):
    def discard(p):
        x,y,z=p; a=abs(x)
        return (z>.378 or z>.322 and a<.055 or a>.18 and z<.036 and z>-.115)
    bmesh.ops.delete(bm,geom=[v for v in bm.verts if discard(v.co)],context='VERTS')
if n in ['front','pilot']:edit(hi,cut)
if n=='head':
    from cap import close_mask
    close_mask(hi)
group(hi,'HIGH')
hi.scale=(7.4,)*3;apply(hi)
lo=hi.copy();lo.data=hi.data.copy();lo.name='low_'+n;group(lo,'LOD0');select(lo);lo.data.materials.clear()
def weld(bm):
    bmesh.ops.remove_doubles(bm,verts=bm.verts[:],dist=.00006)
    print('SOURCE open edges',sum(e.is_boundary for e in bm.edges),flush=True)
edit(lo,weld)
budget,vox=dict(front=(24800,.015),pilot=(24800,.015),head=(6600,.016),sword=(3500,.012),shield=(6500,.018),hands=(3300,.024),feet=(2400,.024))[n]
def mod(kind,**kw):
    m=lo.modifiers.new(kind,kind)
    for k,v in kw.items():setattr(m,k,v)
    bpy.ops.object.modifier_apply(modifier=m.name)
mod('SOLIDIFY',thickness=vox*1.65,offset=0.,use_even_offset=False)
mod('REMESH',mode='VOXEL',voxel_size=vox,adaptivity=0.)
def prune(bm):
    seen=set();remove=[];sizes=[]
    for v in bm.verts:
        if v in seen:continue
        stack=[v];seen.add(v);comp=[]
        while stack:
            p=stack.pop();comp.append(p)
            for e in p.link_edges:
                q=e.other_vert(p)
                if q not in seen:stack.append(q);seen.add(q)
        sizes.append(len(comp))
        if len(comp)<max(400,len(bm.verts)*.002):remove.extend(comp)
    print('ISLANDS',sorted(sizes,reverse=True),'removed verts',len(remove),flush=True)
    bmesh.ops.delete(bm,geom=remove,context='VERTS')
    bmesh.ops.recalc_face_normals(bm,faces=bm.faces[:])
edit(lo,prune)
mod('SMOOTH',factor=.57,iterations=3)
mod('TRIANGULATE')
mod('DECIMATE',ratio=min(1,budget/len(lo.data.polygons)),use_collapse_triangulate=True)
def final(bm):
    print('FINAL',n,len(bm.faces),'nonmanifold',sum(not e.is_manifold for e in bm.edges),flush=True)
    for e in bm.edges:e.smooth=e.calc_face_angle(0)<math.radians(58)
    for f in bm.faces:f.smooth=True
edit(lo,final)
me=lo.data;mt=bpy.data.materials.new(n);mt.use_nodes=True;me.materials.append(mt)
V=np.array([v.co[:] for v in me.vertices]);F=np.array([p.vertices[:] for p in me.polygons])
np.savez(D/'low.npz',v=V,f=F)
subprocess.run([os.environ['XATLAS_PYTHON'],str(Path(os.environ['PYTHONPATH'])/'examples/monster_author/leoric/remake/xatlas_run.py'),str(D/'low.npz'),str(D/'uv.npz'),'2048'],check=True)
uv=np.load(D/'uv.npz')['uv'].reshape(-1,2)
assert np.isfinite(uv).all() and uv.min()>=0 and uv.max()<=1
while me.uv_layers:me.uv_layers.remove(me.uv_layers[0])
me.uv_layers.new(name='UVMap').data.foreach_set('uv',uv.ravel())
hi.hide_render=True;hi.hide_set(True)
bpy.ops.wm.save_as_mainfile(filepath=str(D/'part.blend'))
