import bpy,numpy as np
from mathutils.bvhtree import BVHTree
r=bpy.data.objects['rig']
def geom(n):
 o=bpy.data.objects[n];m=o.data
 return [p.vertices[:] for p in m.polygons if n!='low_figure' or min(m.vertices[j].co.z for j in p.vertices)>10.46]
faces={n:geom(n) for n in ['low_figure','low_cathedral','locks']}
for a in bpy.data.actions:
 r.animation_data.action=a
 hits=[];mins=[];samples=[]
 for i in range(1,int(a.frame_range[1])+1,2):
  bpy.context.scene.frame_set(i);dg=bpy.context.evaluated_depsgraph_get()
  trees={};lo=100
  for o in bpy.data.collections['LOD0'].objects:
   if o.type!='MESH':continue
   m=o.evaluated_get(dg).data;ar=np.empty(len(m.vertices)*3,'f');m.vertices.foreach_get('co',ar);v=ar.reshape(-1,3)
   lo=min(lo,v[:,2].min())
   if o.name in faces:trees[o.name]=BVHTree.FromPolygons(v,faces[o.name])
   if o.name=='low_figure':samples.append(v.copy())
  mins.append(round(float(lo),3))
  for n in ['low_figure','locks']:
   c=len(trees[n].overlap(trees['low_cathedral']))
   if c:hits.append((i//2,n,c))
 print(a.name,'contacts',hits,'floor',mins,'max endpoint distance',np.linalg.norm(samples[-1]-samples[0],axis=1).max())
 if a.name=='dead':dd=samples[0]
 if a.name=='death':dt=samples[-2]
print('DT19 DD',np.abs(dt-dd).max())
