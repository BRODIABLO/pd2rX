import bpy,bmesh,numpy as np
from mathutils.bvhtree import BVHTree
o=bpy.data.objects['Warlord'];me=o.data
bm=bmesh.new();bm.from_mesh(me)
print('nonmanifold',sum(not e.is_manifold for e in bm.edges),'unweighted',sum(not v.groups for v in me.vertices))
v=np.array([p.co[:] for p in me.vertices]);f=np.array([p.vertices[:] for p in me.polygons]);m=np.array([p.material_index for p in me.polygons])
g=np.array([o.vertex_groups[p.groups[0].group].name if p.groups else '' for p in me.vertices])
x,y,z=v[f].mean(1).T
rear=(g[f]=='C_BackCloth_back_cloth1').all(1);front=(g[f]=='C_FrontCloth_front_cloth1').all(1)
# identify both actual legs below knee by connectivity to soles
low=(v[f,2].max(1)<2.42)&(m==0)
ids=set(f[low&(z<.2)].flatten())
while True:
 old=len(ids);ids.update(f[low&np.isin(f,list(ids)).any(1)].flatten())
 if len(ids)==old:break
leg=low&np.isin(f,list(ids)).all(1)
def check(name,a,b):
 A,B=f[a],f[b];u=BVHTree.FromPolygons(v,A,all_triangles=True);w=BVHTree.FromPolygons(v,B,all_triangles=True)
 d=min(min(w.find_nearest(v[i])[3] for i in np.unique(A)),min(u.find_nearest(v[i])[3] for i in np.unique(B)))
 print(name,len(A),len(B),'crossings',len(u.overlap(w)),'nearest sample',round(d,5))
print('tip to floor',v[f[m==2],2].min()-v[:,2].min())
check('boot',m==2,leg&(z<.8))
check('blade vs legs',m==2,leg)
check('front vs legs',front&(z<3.5),leg)
check('rear vs legs',rear&(z<3.5)&~leg,leg)
check('grip vs panels',(m==2)|((m==4)&(x<-1.3)),(front|rear)&(z<3.8))
check('shield vs fan',m==3,(m==0)&(x>.5)&(z>5.1))
check('horn vs fan',(m==1)&(x>.3),(m==0)&(x>.5)&(z>5.1))
check('pommel vs cuff',(m==2)&(z>3.93),(m==0)&(x<-1.1)&(z>3.8))
check('combined hardware vs shield',(m==4)&(x>1.3)&(y<-1.15)&(g[f]=='L_Wrist').all(1),m==3)

from collections import defaultdict
seen=set();comp=[]
for face in bm.faces:
 if face in seen:continue
 stack=[face];seen.add(face);idx=[]
 while stack:
    h=stack.pop();idx.append(h.index)
    for e in h.edges:
        for j in e.link_faces:
            if j not in seen:seen.add(j);stack.append(j)
 comp.append(np.isin(np.arange(len(f)),idx))
def part(n):return next(k for k in comp if k.sum()==n and x[k].mean()>1)
check('glove vs bar',part(3300),part(140))
check('band vs forearm',part(384),m==0)
check('hand vs shield face',part(3300),m==3)
check('pad vs shield',part(380),m==3)
for i in comp:
 if i.sum()==68:
    check('strap anchor vs band',i,part(384))
    check('strap anchor vs pad',i,part(380))
