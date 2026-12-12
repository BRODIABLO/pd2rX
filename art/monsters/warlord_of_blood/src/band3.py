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
edges=[[] for _ in v]
for edge in me.edges:
 i,j=edge.vertices
 edges[i].append(j);edges[j].append(i)
seen=set()
for idx in np.unique(f[m==4]):
 if idx in seen:continue
 comp={idx};q=[idx]
 while q:
  for j in edges[q.pop()]:
   if j not in comp:comp.add(j);q.append(j)
 seen.update(comp)
 if len(comp)==192:F['cuff']=f[np.isin(f,list(comp)).all(1)].tolist()
F['arm']=f[(m==0)&(x>1)&(z>3.7)&(z<4.8)].tolist()
pairs=['cuff arm']
cfg=json.loads(Path('monster.json').read_text())
for act in bpy.data.actions:
 a.animation_data.action=act;a.animation_data.action_slot=act.slots[0]
 N=next(r['frames'] for r in list(cfg['modes'].values())+[dict(clip=n,**v) for n,v in cfg['hd_clips'].items()] if r['clip']==act.name)
 bad={k:[] for k in pairs};floor=[]
 for i in range(N):
  frame=1+i*(act.frame_range[1]-1)/N;sc.frame_set(int(frame),subframe=frame%1)
  mesh=o.evaluated_get(bpy.context.evaluated_depsgraph_get()).data;vv=np.empty(v.size,np.float32);mesh.vertices.foreach_get('co',vv);vv=vv.reshape(-1,3)
  points=vv.tolist();trees={k:BVHTree.FromPolygons(points,t,all_triangles=True) for k,t in F.items()}
  for k in pairs:
   p,q=k.split();n=len(trees[p].overlap(trees[q]))
   if not n:bad[k].append((i,n))
  floor.append([round(float(vv[f[masks[k]],2].min()),3) for k in ['boot','blade','shield','rear']])
 print(act.name,'floor',np.min(floor,axis=0),'last',floor[-1],{k:v for k,v in bad.items() if v},flush=True)
