import bpy, json, sys, numpy as np
from math import *
from mathutils import Vector as V, Quaternion as Q
from pathlib import Path
W=Path(__file__).resolve().parents[1]
o=bpy.data.objects['Warlord'];a=bpy.data.objects['rig'];B=a.pose.bones
a.data.pose_position='POSE';sc=bpy.context.scene;sc.render.fps=50
for act in list(bpy.data.actions):bpy.data.actions.remove(act)
me=o.data
pos=np.array([v.co[:] for v in me.vertices]);x,y,z=pos.T
mat=99+np.zeros(len(pos),int)
for p in me.polygons:mat[list(p.vertices)]=np.minimum(mat[list(p.vertices)],p.material_index)
body=mat==0
adj=[[] for v in pos]
for e in me.edges:
 i,j=e.vertices;adj[i].append(j);adj[j].append(i)
def flood(mask,seeds):
 ids=set(np.where(mask&seeds)[0]);q=list(ids)
 while q:
  for j in adj[q.pop()]:
   if mask[j] and j not in ids:q.append(j);ids.add(j)
 return np.isin(np.arange(len(pos)),list(ids))
# Roll the thumb plate toward the guard, keeping its midpoint on the finger stack.
seen=set()
for idx in np.where((mat==4)&(x<0))[0]:
 if idx in seen:continue
 comp=flood(mat==4,np.arange(len(mat))==idx);seen.update(np.where(comp)[0])
 if comp.sum()==96:
  for i in np.where(comp)[0]:
   v=me.vertices[i];v.co.y-=.048;v.co+=V((0,.104,-.10))*((-.61-v.co.y)/.219)
  print('thumb',comp.sum())
legs=flood(body&(z<2.46),z<.24)
rear=flood(body,(z<2.4)&~legs&(y>0))
front=flood(body&(z<3.69)&(abs(x)<.74)&(y<-.48),~legs&(z<2.4)&(y<0))
arms=flood(body&(z>3.7)&(z<5.18)&(abs(x)>.79),(abs(x)>1.33)&(z<4.6))
print('regions',*[int(r.sum()) for r in (legs,rear,front,arms)])
assert 30<rear.sum()<5000
cloth=['C_FrontCloth_front_cloth1','C_FrontCloth_front_cloth2','C_FrontCloth_front_cltoh3','C_BackCloth_back_cloth1','C_BackCloth_back_cloth2','C_BackCloth_back_cloth3']
names=list(B.keys());ix={n:i for i,n in enumerate(names)}
wt=np.zeros((len(pos),len(names)),np.float32)
def blend(i,n,m,t):
 t=min(1,max(0,t));wt[i,ix[n]]=1-t;wt[i,ix[m]]+=t
for i in np.where(body)[0]:
 u,v,h=pos[i];s='L_' if u>0 else 'R_';r=abs(u)
 if rear[i] or front[i]:
  c=cloth[3:] if rear[i] else cloth[:3]
  if h>3.54:blend(i,'pelvis',c[0],(3.87-h)/.33)
  elif h>3:blend(i,c[0],c[1],(3.54-h)/.54)
  else:blend(i,c[1],c[2],(3-h)/.72)
 elif arms[i] and h<5.16:blend(i,s+'ForeArm',s+'UpperArm',(h-4.60)/.35)
 elif h>5.04 and r>.57:
  blend(i,'chest',s+'Clavicle',(r-.57)/.39)
  if h<5.42 and r>.9:blend(i,s+'UpperArm',s+'Clavicle',(h-5.1)/.32)
 elif h>4.3:blend(i,'spine_02','chest',(h-4.51)/.57)
 elif h>3.83:blend(i,'pelvis','spine_02',(h-4.02)/.28)
 elif h>3:blend(i,'pelvis',s+'Thigh',(3.84-h)/.67)
 elif h>1.1:blend(i,s+'Calf',s+'Thigh',(h-2.33)/.52)
 else:blend(i,s+'Foot',s+'Calf',(h-.44)/.4)
edges=np.array([e.vertices[:] for e in me.edges]);ii,jj=np.vstack([edges,edges[:,::-1]]).T
sel=body[ii]&~rear[ii]&~legs[ii]&(z[ii]>2.4)
ii,jj=ii[sel],jj[sel];kernel=1/np.maximum(.018,np.linalg.norm(pos[ii]-pos[jj],axis=1))**1.6;cnt=np.bincount(ii,weights=kernel,minlength=len(pos));ids=cnt>0
for k in range(34):
 avg=np.zeros_like(wt)
 for j in np.where(wt.any(0))[0]:avg[:,j]=np.bincount(ii,weights=wt[jj,j]*kernel,minlength=len(pos))
 wt[ids]=.42*wt[ids]+.58*avg[ids]/cnt[ids,None]
for side in ('L_','R_'):
 mask=body&(z>2.8)&(z<3.9)
 amt=wt[mask,ix[side+'Calf']]*np.clip((z[mask]-2.8)/.32,0,1)
 wt[mask,ix[side+'Calf']]-=amt;wt[mask,ix[side+'Thigh']]+=amt
# Hold the distal vambrace under the cuff as a unit.
for s,point in [('L_',(1.48,-.821,4.367)),('R_',(-1.59,-.34,4.105))]:
 dist=np.linalg.norm(pos-point,axis=1)
 ids=arms&(dist<.53)
 amount=np.clip((.53-dist[ids])/.26,0,1)
 wt[ids]*=1-amount[:,None];wt[ids,ix[s+'ForeArm']]+=amount
groups={n:o.vertex_groups.get(n) or o.vertex_groups.new(name=n) for n in names if wt[:,ix[n]].any()}
for g in o.vertex_groups:g.remove(np.where(body)[0].tolist())
for i in np.where(body)[0]:
 ids=wt[i].argsort()[-4:];ids=ids[wt[i,ids]>.004]
 for j in ids:groups[names[j]].add([int(i)],float(wt[i,j]/wt[i,ids].sum()),'REPLACE')
for v in me.vertices:
 assert v.groups
o.modifiers[0].name='Vesper plate and mantle'
def rot(x=0,y=0,z=0):return Q((0,0,1),radians(z))@Q((0,1,0),radians(y))@Q((1,0,0),radians(x))
H={p.name:p.bone.head_local.copy() for p in B}
M={p.name:p.bone.matrix_local.to_quaternion() for p in B}
def key(n,q):
 r=M[n].inverted()@q@M[n]
 if n in prev and prev[n].dot(r)<0:r.negate()
 prev[n]=r.copy();b=B[n];b.rotation_mode='QUATERNION';b.rotation_quaternion=r;b.keyframe_insert('rotation_quaternion',frame=frame)
def shift(d):
 b=B['cog'];b.location=M['cog'].inverted()@d;b.keyframe_insert('location',frame=frame)
def plant(s,d,travel,lift,pitch):
 h,k,f=[H[s+n] for n in ('Thigh','Calf','Foot')]
 v=f-h+V((0,travel,lift))-d;l=(k-h).length;m=(f-k).length
 a=(v.length**2+l*l-m*m)/(2*v.length);u=v.normalized();p=V((.18 if s=='L_' else -.18,-1,0))
 knee=a*u+sqrt(max(0,l*l-a*a))*(p-u*p.dot(u)).normalized()
 q=(k-h).rotation_difference(knee);r=(f-k).rotation_difference(v-knee)
 key(s+'Thigh',q);key(s+'Calf',q.inverted()@r);key(s+'Foot',r.inverted()@rot(pitch))
def curve(keys,f):
 for (a,u),(b,v) in zip(keys,keys[1:]):
  if f<=b:
   t=max(0,(f-a)/(b-a));return u+(v-u)*t*t*(3-2*t)
 return keys[-1][1]
from mathutils.bvhtree import BVHTree
tri=np.array([p.vertices[:] for p in me.polygons])
contact=[tri[mask[tri].all(axis=1)].tolist() for mask in (legs,rear)]
def pose(mode,f,N):
 sample=f;drive=brake=lag=0; t=f/N;ph=t*tau;C=lambda *k:curve(k,f)
 walk=mode=='walk';charge=mode=='charge';spin=mode=='whirlwind';fall=mode in ('death','dead')
 dx=0;dy=0;dz=-.045;lean=-3;tw=0;roll=0;arm=-4;elbow=-6;wrist=0;spread=3;shield=-5;guard=0;flare=0;cape=0;yaw=0;bend=0;tilt=0;load=0
 if mode=='neutral':
  beat=.5-.5*cos(ph);lean+=2.1*beat;dz+=.032*beat;shield-=3*beat;arm+=2*sin(ph);tw=1.8*sin(ph);cape=1.6*sin(ph-.8)
 if walk or charge:
  ph=f*tau/8;power=1 if walk else C((0,1),(7,1),(10,0))
  dx=.132*sin(ph-.38)*power;dz-=power*(.125+.065*cos(2*ph-.7));lean+=power*(6 if walk else 18);dy-=.15*power if charge else 0;dz-=.075*power*(1+sin(2*ph));tw=power*9*cos(ph);roll=-4*sin(ph)*power
  arm-=power*(11 if walk else 34);shield-=power*(11 if walk else 34);arm+=power*(19*cos(ph-.35)+(19 if charge else 0));elbow-=5*power;shield-=power*(5*cos(ph)+ (25 if charge else 8));cape=power*(6+3*sin(ph-.8))
 if mode=='attack1' or charge:
  if charge:f=max(0,f-5)*10/6 if f<=11 else f-1
  load=C((0,0),(6,1),(8,.93),(10,0),(16,0));hit=C((0,0),(7,0),(10.8,1),(12,.94),(16,0))
  tw+=-32*load+25*hit;dx+=-.24*load+.21*hit;dy+=.16*load-.32*hit;dz-=.11*load+.32*hit
  drive=C((0,0),(7.8,0),(10,1),(11,.97),(14,.15),(16,0))
  brake=C((0,0),(9,0),(11.3,1),(13,.48),(16,0))
  lag=C((0,0),(10,0),(12,1),(14,-.33),(16,0))
  dy-=.15*drive+(.27*load if charge else 0);dz-=.18*brake+.09*drive
  lean+=9*load-19*hit+37*drive;arm-=12*drive+13*brake;shield-=32*drive;cape+=12*lag
  roll+=-6*load+6*hit
  arm+=C((0,0),(3,-24),(7,-97),(8,-105),(10,-53),(11.7,-12),(16,0))
  elbow+=C((0,0),(6,-53),(8,-47),(10,-12),(12,-8),(16,0))
  wrist+=5.1*drive+C((0,0),(7,-25),(9,-19),(10,-11),(12,2),(16,0))
  spread+=-6*load+13*hit;guard+=17*load+22*hit;shield+=-14*load+12*hit;cape+=7*hit
 if mode in ('skill1','skill2'):
  draw=C((0,0),(6.5,1),(8,.96),(11,0),(16,0));fire=C((0,0),(8,0),(11,1),(12,.86),(16,0))
  dz-=.23*draw+.115*fire;dy+=.15*draw-.28*fire;cape+=7*draw+5*fire
  if mode=='skill1':
   tw=18*draw-29*fire;lean+=6*draw-14*fire;dx=.18*fire-.1*draw
   arm+=12*fire-6*draw;elbow-=17*draw+17*fire;shield+=12*draw-38*fire;guard=7*draw-6*fire
  else:
   tw=-23*draw+18*fire;lean+=-12*draw+8*fire;dx=-.19*draw+.13*fire
   arm+=12*draw-65*fire;elbow-=12*draw+33*fire;wrist-=C((0,0),(8,2),(11.6,25),(16,0));guard=12*draw+31*fire;spread+=15*draw+18*fire
 if mode=='gethit':
  recoil=C((0,0),(1.45,1),(3,.48),(4.3,-.12),(6,0))
  lean+=16*recoil;tw=-10*recoil;arm+=11*recoil;elbow-=9*recoil;shield-=15*recoil;dz-=.12*abs(recoil);dy+=.19*recoil;cape+=4*recoil
 if mode=='sc':
  draw=C((0,0),(4.5,1),(6,0),(10,0));snap=C((0,0),(4,0),(6,1),(7,.83),(10,0))
  dz-=.66*draw+.07*snap;tw=-16*draw+22*snap;lean-=16*draw-6*snap;arm-=20*draw+36*snap;elbow-=32*draw+7*snap;spread+=39*snap;guard+=21*snap;shield-=24*draw;cape+=8*draw
 if spin:
  yaw=360*t;dz=-.38-.12*cos(2*ph);lean=-9+5*sin(ph);roll=6*cos(ph);tw=9*sin(ph-.4)
  spread=52-6*cos(2*ph);arm=-19+9*sin(2*ph);elbow=-12;shield=-15;guard=-6;cape=15+4*sin(2*ph)
 if fall:
  if mode=='dead':f=18
  buckle=C((0,0),(3,.12),(8,1),(11,.89),(16,0),(19,0))
  down=C((0,0),(4,.07),(9,.25),(14.5,1),(16,.96),(18,1),(19,1))
  tilt=91*down;bend=56*buckle+12*down;lean+=-22*buckle+4*down;dy=1.54*down+.72*buckle;flare=8*down
  tw=-13*buckle+4*down;spread+=45*down+19*buckle;arm-=28*buckle-2*down;elbow-=12*buckle;guard=30*down+12*buckle;shield+=25*down-9*buckle;cape+=12*buckle-3*down
 d=V((dx,dy,dz));key('cog',rot(tilt,0,yaw));shift(d)
 for s,off in [('R_',0),('L_',pi)]:
  p=(ph+off)%tau;travel=lift=pitch=0
  if walk or charge:
   stride=(.69 if walk else .91)*power
   travel=-stride*(1-2*p/pi if p<pi else -cos(p-pi))
   lift=(.35 if walk else .54)*max(0,-sin(p))**1.5*power
   pitch=power*curve([(0,-10),(pi/4,0),(pi*.8,0),(pi,10),(pi*1.32,19),(pi*1.78,-17),(tau,-10)],p)
   lift+=max(0,-pitch*.005,pitch*.017)
   if charge:
    plantstep=curve([(0,0),(7,0),(9,1),(12,1),(16,0)],sample)
    travel=travel*(1-plantstep)+(-.88 if s=='R_' else .32)*plantstep
    lift*=1-plantstep;pitch*=1-plantstep
  if fall:
   key(s+'Thigh',rot(-bend,(-1 if s=='L_' else 1)*flare));key(s+'Calf',rot(1.74*56*buckle));key(s+'Foot',rot(-.6*56*buckle+12*down))
  elif spin:
   free=max(0,sin(p))**2
   plant(s,d,.34*cos(p),.36*free,15*free)
   key(s+'Foot',B[s+'Foot'].bone.matrix_local.to_quaternion()@B[s+'Foot'].rotation_quaternion@M[s+'Foot'].inverted()@rot(z=-20*cos(p)))
  else:plant(s,d,travel,lift,pitch)
 for n,r in [('spine_01',.32),('spine_02',.43),('chest',.25)]:key(n,rot(lean*r,roll*r,tw*r))
 key('head',rot(-.53*lean,-.5*roll,-.56*tw))
 key('R_Clavicle',rot(.12*arm,0,.10*tw));key('L_Clavicle',rot(.15*shield,0,-.15*guard))
 key('R_UpperArm',rot(.88*arm,spread,-19*load));key('R_ForeArm',rot(elbow));key('R_Wrist',rot(wrist))
 key('L_UpperArm',rot(.85*shield,-guard));key('L_ForeArm',rot(-.23*shield));key('L_Wrist',rot())
 rest_panel=[]
 for j,n in enumerate(cloth):
  amt=(-1 if j<3 else 1);r=j%3
  sweep=(max(0,-dz*45+dy*42)+4 if not fall else 68*buckle) if j<3 else 0
  if (walk or charge) and j<3:sweep+=23*power
  if charge and j<3:sweep+=curve([(0,0),(5,0),(7,10),(9,25),(10,25),(11,9),(13,0)],sample)
  if charge and j==3:cape+=curve([(0,10),(7,10),(8,16),(10,0)],sample)
  settle=curve([(0,0),(14,0),(15,.28),(16,.64),(18,1)],f) if fall and j>=3 else 0
  q=rot((-sweep if r==0 else (.54*sweep if j==2 and (walk or charge) else 0))+amt*(.6,.32,.18)[r]*(2+cape)+(.85*sin(ph-r*.8) if walk or mode=='neutral' else 0),settle*(.3,.6,1)[r]+((-10,-6,-4)[r] if spin and j>=3 else 0),settle*(0,0,1.6)[r])
  key(n,q)
  if fall and j>=3:rest_panel.append(q)
 if fall and settle:
  # Restrict the drape by the shin silhouette at this pose. Carry most of the bend in the tips.
  def drape(alpha):
   for n,q,angle in zip(cloth[3:],rest_panel,(2,6,33)):
    B[n].rotation_quaternion=M[n].inverted()@q@rot(-angle*alpha)@M[n]
   bpy.context.view_layer.update()
   mesh=o.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
   vv=np.empty(pos.size,np.float32);mesh.vertices.foreach_get('co',vv);points=vv.reshape(-1,3).tolist()
   shin,hem=[BVHTree.FromPolygons(points,fs,all_triangles=True) for fs in contact]
   return bool(shin.overlap(hem))
  lo,hi=0,1
  for _ in range(7):
   mid=(lo+hi)/2
   if drape(mid):hi=mid
   else:lo=mid
  alpha=.94*lo*settle
  print('DRAPE',f,alpha)
  for n,q,angle in zip(cloth[3:],rest_panel,(2,6,33)):key(n,q@rot(-angle*alpha))
 if fall or spin:
  bpy.context.view_layer.update();obj=o.evaluated_get(bpy.context.evaluated_depsgraph_get());v=np.empty(len(pos)*3,np.float32);obj.data.vertices.foreach_get('co',v)
  d.z-=v[2::3].min();shift(d)
cfg=json.loads((W/'monster.json').read_text())
cfg['aliases']={'knockback':'gethit','leap_windup_attack':'charge'}
cfg['hd_clips']={n:dict(frames=N,speed=256,hd_length=N/25) for n,N in [('charge',17),('whirlwind',8),('sc',10)]}
cfg['skills']={str(i):dict(name=n,state=15+k,clips=[clip],loop=clip=='whirlwind') for k,(i,n,clip) in enumerate([(486,'MonCharge','charge'),(579,'UberTalicWhirlwind','whirlwind'),(578,'UberTalicBlaze','sc'),(429,'Blink','sc')])}
# Reserve explicit hosts to keep skill2 in attack2.
for name,host in [('charge','leap_air_attack'),('whirlwind','leap_land'),('sc','leap_land_attack')]:
 cfg['hd_clips'][host]=cfg['hd_clips'].pop(name)
 for v in cfg['skills'].values():
  if v['clips']==[name]:v['clips']=[host]
cfg['aliases']['leap_windup_attack']='leap_air_attack'
(W/'monster.json').write_text(json.dumps(cfg,indent=1))
for v in list(cfg['modes'].values())+[dict(clip=n,**v) for n,v in cfg['hd_clips'].items()]:
 name=v['clip'];mode={'leap_air_attack':'charge','leap_land':'whirlwind','leap_land_attack':'sc'}.get(name,name)
 if 'pilot' in sys.argv and mode not in ('neutral','attack1','walk'):continue
 act=bpy.data.actions.new(name);act.use_fake_user=True;a.animation_data_create();a.animation_data.action=act
 prev={};N=v['frames'];steps=4*N
 for i in range(steps+1):
  frame=1+2*i/4*256/v['speed'];pose(mode,i/4,N)
 for fc in act.fcurves:
  for k in fc.keyframe_points:k.interpolation='LINEAR'
 print('KEYS',name,act.frame_range[:],flush=True)
# DD is a held sample, including the solver-dependent channels. Never recompute its first pose.
last={(c.data_path,c.array_index):c.evaluate(37) for c in bpy.data.actions['death'].fcurves}
# 60 Hz resampling straddles frame 18. Hold the endpoint across both bracketing samples.
for c in bpy.data.actions['death'].fcurves:
 for k in c.keyframe_points:
  if k.co.x>=36:k.co.y=last[c.data_path,c.array_index]
 c.update()
for c in bpy.data.actions['dead'].fcurves:
 value=last[c.data_path,c.array_index]
 for k in c.keyframe_points:k.co.y=value
 c.update()
 assert all(c.evaluate(t)==value for t in (1,2,3))
print('DD held channels',len(last))
a.animation_data.action=bpy.data.actions['neutral'];sc.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(W/'master.blend'))
