import bpy,bmesh
from mathutils.bvhtree import BVHTree
a={}
for o in bpy.data.objects:
 if o.type!='MESH':continue
 b=bmesh.new();b.from_mesh(o.data);b.faces.ensure_lookup_table()
 a[o.name]=(b,BVHTree.FromBMesh(b))
 print('mesh',o.name,'bad edges',sum(not e.is_manifold for e in b.edges))
b,t=a['low_figure']
for n in ['low_cathedral','locks','gold']:
 c,u=a[n];pairs=t.overlap(u);z=[b.faces[i].calc_center_median().z for i,j in pairs]
 print('figure with',n,len(z),min(z,default=0),max(z,default=0))
print('locks to crest',len(a['locks'][1].overlap(a['low_cathedral'][1])))
for i in [-1,1]:
 print('hand cross faces',sum(1 for k,j in t.overlap(t) if k<j and b.faces[k].calc_center_median().x*i>2.12 and not set(b.faces[k].verts)&set(b.faces[j].verts)))
