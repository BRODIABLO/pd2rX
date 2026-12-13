import bpy,math
from pathlib import Path
W=Path(__file__).resolve().parents[1]
rig=bpy.data.objects['rig']
bpy.context.view_layer.objects.active=rig
bpy.ops.object.mode_set(mode='EDIT')
B=rig.data.edit_bones
for i in range(5):
 b=B['C_lower_cloth_0'+str(i+1)]
 b.head=(0,-.13,6.42-i*1.21);b.tail=(0,-.13,5.21-i*1.21)
for s,p in [(-1,'R_'),(1,'L_')]:
 for tag,r in [('finger_A_',-.09),('finger_B_',.09),('thumb_A_',.21)]:
  for j,key in enumerate('ABC'):
   def pos(k):
    t=(.32 if r>.2 else .58)+k*.175
    return (s*(2.30+.64*t+.77*r),-.305-.19*t-.45*r,7.713-.77*t+.64*r)
   b=B[p+tag+key];b.head=pos(j);b.tail=pos(j+1)
bpy.ops.object.mode_set(mode='OBJECT')
def ramp(t):
 u=min(1,max(0,t));return u*u*(3-2*u)
for o in bpy.data.collections['LOD0'].objects:
 if o.type!='MESH':continue
 o.vertex_groups.clear()
 G={b.name:o.vertex_groups.new(name=b.name) for b in rig.data.bones}
 # Trace the open forearm surface up from each wrist without jumping across the gap to the mantle.
 adj=[[] for _ in o.data.vertices]
 for e in o.data.edges:
  i,j=e.vertices;adj[i].append(j);adj[j].append(i)
 seeds=[v.index for v in o.data.vertices if abs(v.co.x)>2.25 and v.co.z<7.75]
 arm=set(seeds)
 for i in seeds:
  for j in adj[i]:
   x,y,z=o.data.vertices[j].co
   if j not in arm and z<9.48 and abs(x)>.92 and (z<8.59 or (abs(x)>1.32-.43*(z-8.65) and -.61<y<.04)):
    arm.add(j);seeds.append(j)

 for v in o.data.vertices:
  x,y,z=v.co;r=abs(x);p='R_' if x<0 else 'L_'
  if o.name=='low_cathedral':
   a=ramp((z-10.04)/2.36);l=ramp((x+.65)/1.3)
   w={'chest':1-a,'L_spike_01':a*l,'R_spike_01':a*(1-l)}
  elif o.name=='gold':w={'spine_02':1}
  elif o.name=='locks':
   a=ramp((z-9.72)/1.25);w={'head':a,'chest':1-a}
  elif z<6.38 or (z<7.97 and r<1.67):
   k=min(5,max(0,(6.30-z)/1.21+.5));i=int(k);a=k-i
   names=['spine_01']+['C_lower_cloth_0'+str(j) for j in range(1,6)]+['pelvis']
   if z>6.9:
    a=ramp((z-6.9)/.65);w={'spine_01':1-a,'spine_02':a}
   else:w={names[i]:1-a,names[i+1]:a}
  elif v.index in arm and z<8.29:
   t=(r-2.298)*.6402-(z-7.713)*.7682;d=(r-2.298)*.7682+(z-7.713)*.6402
   a=ramp((t+.22)/.45)
   thumb=d-y>.65 and t<.8
   q=p+('thumb_A_' if thumb else 'finger_A_' if d<0 else 'finger_B_')
   f=ramp((t-(.32 if thumb else .49))/.26);g=ramp((t-.80)/.21)
   w={p+'ForeArm':1-a,p+'Wrist':a-f,q+'A':f*(1-g),q+'B':f*g}
  elif z>10.38 or (r<.71 and z>9.96):
   a=ramp((z-10.04)/.8);w={'head':a,'chest':1-a}
  else:
   # Blend the fused mantle toward the clavicle at the armpit. Keep the inner hanging flap on the torso.
   edge=.60+max(0,9.96-z)*.57
   a=ramp((r-edge+.11)/.43)*ramp((10.49-z)/.57)
   if x<0:a*=1-.88*ramp((abs(y+.235)-.19)/.32)*ramp((9.66-z)/.86)
   if v.index in arm:a=max(a,ramp((9.57-z)/.6))
   elif x<0 and z<9.39:a*=.18+.82*ramp((z-8.7)/.69)
   e=ramp((8.98-z)/.63)
   l=ramp((r-.45)/.6)*ramp((z-8.56)/1.07)
   h=ramp((8.65-z)/.95)
   w={p+'ForeArm':a*e,p+'UpperArm':a*(1-e),p+'Clavicle':(1-a)*l,'chest':(1-a)*(1-l)*(1-h),'spine_02':(1-a)*(1-l)*h}
  for n,a in w.items():
   if a>0:G[n].add([v.index],a,'REPLACE')
 # Carry tension along the short edges in the fused armpit. Pin the outer elbow and the rib line.
 if o.name=='low_figure':
  import numpy as np
  xyz=np.array([v.co[:] for v in o.data.vertices])
  x,y,z=xyz.T
  weights=np.zeros((len(x),len(G)))
  for v in o.data.vertices:
   for g in v.groups:weights[v.index,g.group]=g.weight
  core=(x<-.62)&(x>-1.94)&(z>7.98)&(z<10.5)
  idx=np.flatnonzero(core)
  ii,jj=np.array([(k,j) for k,i in enumerate(idx) for j in adj[i]]).T
  influence=1/np.maximum(.02,np.linalg.norm(xyz[idx[ii]]-xyz[jj],axis=1))**1.65
  influence/=np.bincount(ii,influence)[ii]
  cols=np.nonzero(weights[np.unique(jj)].sum(0)>0)[0]
  a=weights[:,cols].copy()
  for _ in range(94):
   b=np.zeros((len(idx),len(cols)))
   np.add.at(b,ii,a[jj]*influence[:,None])
   a[idx]=.19*a[idx]+.81*b
  for i in idx:
   v=o.data.vertices[int(i)]
   for g in list(v.groups):o.vertex_groups[g.group].remove([int(i)])
   for j in a[i].argsort()[-4:]:
    if a[i,j]>.0001:o.vertex_groups[int(cols[j])].add([int(i)],float(a[i,j]),'REPLACE')

bpy.ops.wm.save_as_mainfile(filepath=str(W/'fitted.blend'))
