import bpy,sys,math,numpy as np,json
from math import sin,cos,pi,radians
from mathutils import Vector,Quaternion,Matrix
from pathlib import Path
W=Path(__file__).resolve().parents[1]
sc=bpy.context.scene;sc.render.fps=30
rig=bpy.data.objects['rig'];rig.data.pose_position='POSE'
for a in list(bpy.data.actions):bpy.data.actions.remove(a)
P=rig.pose.bones
B={b.name:b.matrix_local.to_quaternion() for b in rig.data.bones}
Q=lambda a,t:Quaternion(a,radians(t))
X=lambda t:Q((1,0,0),t)
Y=lambda t:Q((0,1,0),t)
Z=lambda t:Q((0,0,1),t)
def rot(n,q):
 p=P[n];p.rotation_mode='QUATERNION';k=B[n].inverted()@q@B[n]
 if n in prev and k.dot(prev[n])<0:k.negate()
 prev[n]=k.copy();p.rotation_quaternion=k;p.keyframe_insert(data_path='rotation_quaternion',frame=frame)
def smooth(t):
 t=min(1,max(0,t));return t*t*(3-2*t)
def mix(keys,t):
 for (i,a),(j,b) in zip(keys,keys[1:]):
  if t<=j:return np.array(a)+(np.array(b)-a)*smooth((t-i)/(j-i))
 return np.array(keys[-1][1])
# Angles from pendant, toward cast axis, for humerus, radius, palm, roll, knuckles.
rest=[17,4,23,39,13,43,0,11]
wide=[112,13,137,26,143,30,22,-4]
gather=[38,25,96,130,111,123,8,22]
reach=[86,74,91,101,98,101,3,4]
rear=[53,-32,47,-9,32,6,-3,13]
def pose(t):
 u=t*pi/8;bob=sin(u);lag=sin(u-.91)
 a,b=rest.copy(),rest.copy()
 tilt=yaw=roll=nod=trail=fall=0;lift=0;flex=0;drift=0
 if name in ('neutral','walk'):
  glide=name=='walk'
  lift=(.068 if glide else .135)*bob
  tilt=(10 if glide else 0)+1.25*lag;yaw=2.6*sin(u+.65);nod=-.55*tilt+1.3*cos(u)
  roll=1.3*sin(u-.3);trail=(21 if glide else 2)+3.1*sin(u-1.5);drift=3*cos(u)
  for s,h in [(-1,a),(1,b)]:
   h[0]+=2*lag+s*1.5+(9 if glide else 0);h[1]-=30 if glide else 0
   h[2]+=3*sin(u-1.15)+s*2;h[3]+=s*8-(58 if glide else 0);h[4]+=5*sin(u-1.85);h[5]-=59 if glide else 0;h[7]+=4*cos(u)
 elif name in ('death','dead'):
  t=20 if name=='dead' else t
  fall,tilt,nod,roll,yaw,flex=mix([(0,[0,0,0,0,0,0]),(3,[0,15,12,5,4,1]),(5,[-5,-7,-8,-6,-4,2]),(8,[12,19,13,-4,6,3]),(11,[43,25,12,7,7,4]),(14,[84,6,1,5,5,5]),(16,[87,-2,0,3,4,6]),(19,[88,1,0,1,3,7])],t)
  lift=mix([(0,0),(3,-.23),(5,.26),(9,-2.2),(14,-5.05),(16,-4.94),(19,-5.23)],t)
  trail=mix([(0,0),(5,2),(9,39),(12,24),(14,-5),(16,1),(19,-4)],t)
  drift=mix([(0,0),(6,1),(10,-12),(14,15),(17,22),(19,21)],t)
  a=mix([(0,rest),(3,gather),(6,[68,4,94,46,78,50,9,15]),(10,[58,-21,50,0,31,25,0,14]),(14,[75,1,103,2,112,0,0,16]),(19,[66,0,92,1,96,0,0,19])],t)
  b=mix([(0,rest),(4,gather),(7,[84,9,110,31,96,34,8,10]),(12,[43,0,41,5,28,4,0,11]),(16,[39,0,28,1,24,2,1,15]),(19,[35,0,23,0,18,0,0,19])],t)
 else:
  i,j,k,m,load,fire,la,lb,fa,fb=motions[name]
  tilt,yaw,roll,nod,lift=mix([(0,[0]*5),(i,load),(j,fire),(k,np.array(fire)*.76),(m,[0]*5)],t)
  def gesture(l,f):
   return mix([(0,rest),(i,l),(j,f),(k,np.array(f)*.88+np.array(rest)*.12),(m,rest)],t)
  a=gesture(la,fa);b=gesture(lb,fb)
  trail=mix([(0,0),(i,1),(k+1,26 if name in ("attack1","skill1") else 11 if name!='gethit' else 2),(m,0)],t)
  drift=mix([(0,0),(j,-fire[1]*.13),(m,0)],t)
 rot('cog',X(fall))
 for n,r in [('spine_01',.13),('spine_02',.21),('spine_03',.32),('chest',.34)]:
  rot(n,Z(yaw*r)@X(tilt*r)@Y(roll*r))
 for n,h in [('neck_01',.3),('neck_02',.32),('head',.38)]:rot(n,X(nod*h)@Z(-yaw*.74*h))
 for i in range(5):
  sway=sin(u-.6*i) if name in ('neutral','walk') else 0
  rot('C_lower_cloth_0'+str(i+1),X(trail*[.31,.32,.23,.12,.02][i]+sway*.86-(smooth((t-12)/6)*[0,0,2,10,12][i] if name in ("death","dead") else 0))@Y(drift*[.22,.44,.62,-.14,-.52][i]+sway*.7))
 for s,p,h in [(-1,'R_',a),(1,'L_',b)]:
  e,az,f,af,g,ag,tw,curl=h
  clav=Y(-s*(e-17)*.12)@Z(-s*(az-4)*.12)
  rot(p+'Clavicle',clav)
  # Orient each segment independently in the thoracic frame.
  qs=[]
  for n,el,an,spin in [('UpperArm',e,az,0),('ForeArm',f,af,tw*.55),('Wrist',g,ag,tw)]:
   v=(rig.data.bones[p+n].tail_local-rig.data.bones[p+n].head_local).normalized()
   restq=Z(math.degrees(math.atan2(v.y,s*v.x))*s)@Y(-s*math.degrees(math.acos(-v.z)))
   target=Z(-s*an)@Y(-s*el)@Vector((0,0,-1))
   shortest=v.rotation_difference(target)
   turn=Z(-s*an)@Y(-s*el)@Z(s*spin)@restq.inverted()
   qs.append(shortest.slerp(turn, .25 if n=="UpperArm" else .72 if n=="ForeArm" else 1))
  for n,parent,q in zip(['UpperArm','ForeArm','Wrist'],[clav]+qs,qs):rot(p+n,parent.inverted()@q)
  for d in ('finger_A_','finger_B_','thumb_A_'):
   rot(p+d+'A',X(-curl*(.5 if d=='thumb_A_' else 1))@Y(s*(2 if d=='finger_A_' else -2)))
   rot(p+d+'B',X(-curl*.76))
  drop=mix([(0,0),(9,0),(13,.19),(15,.83),(17,1.05),(19,1)],t) if name in ('death','dead') else 0
  rot(p+'spike_01',clav.inverted()@X(-.09*tilt+flex*.52+drop*28)@Y(s*flex*.68-.22*roll-drop*43))
 cog=P['cog']
 def translate(z):cog.location=B['cog'].inverted()@Vector((0,0,z))
 translate(lift)
 if name in ('death','dead'):
  bpy.context.view_layer.update();dg=bpy.context.evaluated_depsgraph_get()
  lo=100
  for ob in bpy.data.collections['LOD0'].objects:
   if ob.type!='MESH':continue
   mesh=ob.evaluated_get(dg).data
   xyz=np.empty(len(mesh.vertices)*3,dtype='f');mesh.vertices.foreach_get('co',xyz)
   lo=min(lo,float(xyz[2::3].min()))
  translate(lift+.045-lo if t>=7 else lift+max(0,.045-lo))
 cog.keyframe_insert(data_path='location',frame=frame)
motions={}
motions['skill2']=(3,5,7,15,[9,-3,0,6,-.15],[-9,2,0,-8,.27],gather,gather,wide,wide)
exec((W/'src/gestures.py').read_text())
pilot='pilot' in sys.argv
for name,N in (dict(walk=16,skill2=16) if pilot else dict(neutral=16,walk=16,attack1=16,skill1=16,skill2=16,skill3=10,gethit=4,death=20,dead=1)).items():
 act=bpy.data.actions.new(name);act.use_fake_user=True;rig.animation_data_create();rig.animation_data.action=act
 prev={}
 for i in range(N*2+1):
  frame=1+i;pose(i/2)
 for fc in act.fcurves:
  for pt in fc.keyframe_points:pt.interpolation='LINEAR'
 print(name,act.frame_range[:])
rig.animation_data.action=bpy.data.actions['walk' if pilot else 'neutral'];sc.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(W/('pilot.blend' if pilot else 'master.blend')))
