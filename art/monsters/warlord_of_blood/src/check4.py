import bpy,numpy as np,json
from mathutils.bvhtree import BVHTree
from pathlib import Path
o=bpy.data.objects['Warlord'];a=bpy.data.objects['rig'];sc=bpy.context.scene
me=o.data;f=np.array([p.vertices[:] for p in me.polygons]);m=np.array([p.material_index for p in me.polygons]);v=np.array([p.co[:] for p in me.vertices])
g=np.array([o.vertex_groups[max(p.groups,key=lambda t:t.weight).group].name for p in me.vertices])
x,y,z=v[f].mean(1).T
leg=(m==0)&(z<2.42)&np.array([all('Calf' in n or 'Foot' in n or 'Thigh' in n for n in names) for names in g[f]])
panel=(m==0)&np.array([all('Cloth' in n for n in names) for names in g[f]])
masks=dict(blade=m==2,lower=leg,front=panel&(y<0),rear=panel&(y>=0),fan=(m==0)&(x>.5)&(z>5.1),shield=m==3,horn=(m==1)&(x>.3),helm=m==1,cap=(m==0)&(x<-.5)&(z>5.1),boot=leg&(z<.7))
pairs=['front lower','rear lower','blade lower','blade front','blade cap','blade helm','horn fan','shield fan','shield helm','shield front','shield lower']
F={k:f[mask].tolist() for k,mask in masks.items()}
cfg=json.loads(Path('monster.json').read_text())
for act in bpy.data.actions:
 a.animation_data.action=act;a.animation_data.action_slot=act.slots[0]
 N=next(r['frames'] for r in list(cfg['modes'].values())+[dict(clip=n,**v) for n,v in cfg['hd_clips'].items()] if r['clip']==act.name)
 bad={k:[] for k in pairs};floor=[]
 for i in range(N):
  frame=1+i*(act.frame_range[1]-1)/N;sc.frame_set(int(frame),subframe=frame%1)
  mesh=o.evaluated_get(bpy.context.evaluated_depsgraph_get()).data;vv=np.empty(v.size,np.float32);mesh.vertices.foreach_get('co',vv);vv=vv.reshape(-1,3)
  if (act.name=='attack1' and i>=8 or act.name=='leap_air_attack' and i>=8 or act.name=='dead'):
   ids=np.unique(f[m==2]);vec=vv[ids[v[ids,2].argmin()]]-vv[ids[v[ids,2].argmax()]]
   print('direction',act.name,i,vec.round(2))
   if act.name=='dead':
    for h in np.arange(.5,4,.4):
     ids=np.unique(f[masks['rear']]);ids=ids[abs(v[ids,2]-h)<.2]
     if len(ids):print('rear',round(h,1),vv[ids].min(0).round(2),vv[ids].max(0).round(2))
  points=vv.tolist();trees={k:BVHTree.FromPolygons(points,t,all_triangles=True) for k,t in F.items()}
  for k in pairs:
   p,q=k.split();n=len(trees[p].overlap(trees[q]))
   if n:bad[k].append((i,n))
  floor.append([round(float(vv[f[masks[k]],2].min()),3) for k in ['boot','blade','shield','rear']])
 print(act.name,'floor',np.min(floor,axis=0),'last',floor[-1],{k:v for k,v in bad.items() if v},flush=True)
