import bpy,numpy as np
from mathutils.bvhtree import BVHTree

def geom(n):
 m=bpy.data.objects[n].data
 return np.array([v.co[:] for v in m.vertices]),[p.vertices[:] for p in m.polygons]
v,f=geom('low_figure')
for side in [-1,1]:
 hand=v[(side*v[:,0]>2.12)&(v[:,2]<8)]
 skirt=v[(abs(v[:,0])<1.75)&(v[:,2]<7.9)&(v[:,2]>5.5)]
 print('hand and skirt vertex gap',side,min(np.linalg.norm(skirt-p,axis=1).min() for p in hand))
crest=BVHTree.FromPolygons(*geom('low_cathedral'))
for n in ('low_figure','locks'):
 v,f=geom(n)
 if n=='low_figure':f=[p for p in f if min(v[list(p),2])>10.43]
 for deg in (-30,-15,0,15,30):
  a=np.radians(deg);c=np.cos(a);s=np.sin(a)
  w=v.copy();w[:,0]=c*v[:,0]-s*(v[:,1]+.38);w[:,1]=s*v[:,0]+c*(v[:,1]+.38)-.38
  print('head clearance',n,deg,len(crest.overlap(BVHTree.FromPolygons(w,f))))

  if n=='locks':
   o=bpy.data.objects[n]
   h=np.array([sum(g.weight for g in v.groups if o.vertex_groups[g.group].name=='head') for v in o.data.vertices])
   print('weighted locks',deg,len(crest.overlap(BVHTree.FromPolygons(v+(w-v)*h[:,None],f))))
