import sys,bmesh,numpy as np
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from views import *
for o in list(bpy.data.objects):bpy.data.objects.remove(o)
S=12/.825
def ramp(v):
 v=np.clip(v,0,1);return v*v*(3-2*v)
pieces=[]
def shape(n,side=-1):
 o=read(n);me=o.data;v=np.empty(len(me.vertices)*3,'f');me.vertices.foreach_get('co',v);v=v.reshape(-1,3)
 x,y,z=v.copy().T;drop=np.zeros(len(x),bool)
 if n=='front':
  drop=(z>.172)|((y>.052)&(z>-.04))|((abs(x)>.101)&((abs(x)-.158)*.64-(z+.004)*.768>-.037))
  # Reduce white strands on the chest by retracting into the collar.
  v[:,1]+=ramp((z-.135)/.043)*ramp((.06-abs(x))/.03)*ramp((-y-.038)/.014)*.009
 elif n=='head':
  t=ramp((-.16-z)/.335);a=np.arctan2(y+.04,x);hair=ramp((np.hypot(x,y+.035)-.19)/.12)
  k=np.clip((-.17-z)/.322,0,1)
  v[:,0]=x*.112*(1+.13*t-.18*k**5)+.0048*t*np.sin(9*a+10*k)
  v[:,1]=y*.101-.019-.010*t-.009*t*hair+.004*t*np.cos(7*a+8*k)
  v[:,2]=.258+(z-.146)*.116-k*(.030+hair*(.023+.016*np.sin(13*a)+.012*np.sin(25*a)))-.009*t
 elif n=='spine':
  h=.498+(z-.498)*.402
  v[:,0]=-x*.359;v[:,1]=-y*.455+.004+.066*ramp((h-.121)/.116)+.018*ramp((h-.24)/.26);v[:,2]=h
 else:
  u=(z+.06)*.19;drop=u>.049
  f=ramp(u/.045);a=np.deg2rad(-65+15*f)
  dx=x+.01+.016*f;dy=y-.045-.009*f
  r=.19*(dx*np.cos(a)-dy*np.sin(a));d=.19*(dx*np.sin(a)+dy*np.cos(a))
  r=r*(1+.48*ramp((-u-.026)/.038));r=r*(1+.13*f)-.003*f;d=d+.001*f;v[:,0]=side*(.158-.64*u-.768*r);v[:,1]=-.021+.11*u+d;v[:,2]=-.004+.768*u-.64*r
 v*=S;v[:,2]+=.6+.493*S
 me.vertices.foreach_set('co',v.ravel());me.update()
 if drop.any() or side==1:
  bm=bmesh.new();bm.from_mesh(me)
  bmesh.ops.delete(bm,geom=[q for q in bm.verts if drop[q.index]],context='VERTS')
  if side==1:bmesh.ops.reverse_faces(bm,faces=bm.faces[:])
  bm.to_mesh(me);bm.free()
 tex(o);pieces.append(o)
for n in ['front','head','hand_palm']:shape(n)
shape('hand_palm',1)
select(pieces[0])
for o in pieces:o.select_set(True)
bpy.ops.object.join();body=pieces[0];body.name='figure'
shape('spine');sp=pieces[-1];sp.name='cathedral'
for o in [body,sp]:
 me=o.data;v=np.empty(len(me.vertices)*3,'f');me.vertices.foreach_get('co',v)
 f=np.empty(len(me.loops),'i');me.loops.foreach_get('vertex_index',f)
 np.savez(W/'high'/(o.name+'.npz'),v=v.reshape(-1,3),f=f.reshape(-1,3))
bpy.ops.wm.save_as_mainfile(filepath=str(W/'sculpt.blend'))
camera()
for mode in ['colour','clay']:
 for name,a in angles.items():render('seat'+mode,(0,0,7.6),16.2,name,a,mode,768)
 for name,t,w,a in [('head',(0,-.3,11.15),3.6,0),('profile',(0,0,11),4,90),('rear',(0,0,11),6,155),('arm',(-2.38,-.3,7.72),2.75,0),('chest',(0,0,9.5),4.4,0)]:render('seat'+mode,t,w,name,a,mode,512)
