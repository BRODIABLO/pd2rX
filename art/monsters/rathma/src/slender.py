import sys,bpy,numpy as np
from pathlib import Path
W=Path(__file__).resolve().parents[1];sys.path.insert(0,str(W/'src'))
from digits import frame
def smooth(x):
 a=np.clip(x,0,1);return a*a*(3-2*a)
def thin(v):
 t,r,d=frame(v)
 m=(abs(v[:,0])>1.86)&(t>-.26)&(abs(r)<.64)
 t,r,d=t[m],r[m],d[m]
 w=smooth((t+.26)/.53)
 # Local coordinates along each ray. Keep interphalangeal joints fuller than the intervening shaft.
 centers=np.array([[-.325,-.065],[-.115,-.145],[.085,-.215],[.275,-.33]])
 slopes=np.array([[-.49,-.067],[-.242,-.152],[-.037,-.277],[.13,-.223]])
 tips=np.array([1.01,1.17,1.23,1.11])
 roots=np.array([.602,.648,.655,.60])
 c=centers[None,:,:]+(t[:,None,None]-.95)*slopes
 i=np.argmin(((c-np.stack([r,d],axis=1)[:,None,:])**2).sum(2),1)
 cr,cd=c[np.arange(len(t)),i].T
 u=(t-roots[i])/(tips[i]-roots[i])
 finger=smooth((t-.57)/.17)
 thumb=smooth((r-d-.305)/.17)*smooth((.82-t)/.19)
 cr=cr*(1-thumb)+(.226+.56*(t-.4))*thumb
 cd=cd*(1-thumb)+(-.33-.66*(t-.4))*thumb
 f=np.maximum(finger,thumb)
 knuckle=np.exp(-((u-.43)/.095)**2)+.65*np.exp(-((u-.76)/.085)**2)
 width=.627+.10*knuckle-.14*smooth((u-.75)/.25)
 width=width*(1-thumb)+thumb*(.73-.12*smooth((t-.48)/.17))
 # Narrow palm and fan and compress depth about the palm's tilted plane.
 dr=(r-cr)*f*(1-width)
 dd=(d-cd)*f*(1-width)
 rr=(r-dr)*(1-.225*w)
 plane=-.19*t-.45*r
 depth=d-dd-(d-plane)*w*(.37-.18*f)
 tt=t-.036*w*t
 v[m,0]=np.sign(v[m,0])*(2.298+.6402*tt+.7682*rr)
 v[m,1]=depth-.305
 v[m,2]=7.713-.7682*tt+.6402*rr
for name in ['low_figure','figure']:
 o=bpy.data.objects[name];me=o.data
 v=np.empty(len(me.vertices)*3,'f');me.vertices.foreach_get('co',v);v=v.reshape(-1,3)
 thin(v);me.vertices.foreach_set('co',v.ravel());me.update()
 if name=='low_figure':
  np.savez(W/'parts/figure/fine.npz',v=v,f=np.load(W/'parts/figure/low.npz')['f'])
  for m in list(me.materials):me.materials.clear()
  m=bpy.data.materials.new('rathma_skin');m.use_nodes=True;me.materials.append(m)
bpy.ops.wm.save_as_mainfile(filepath=str(W/'parts/figure/slender.blend'))
