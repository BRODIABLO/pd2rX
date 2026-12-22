"""D2RLoader Multiplayer panel in Dark Cathedral style (Vincent: square framings and the vertical separator as clean crimson lines,
no gold). Sprites the panel draws were read from the running game's layout. Usage:
  cathedral_multiplayer.py <pd2rX root> <folder with native sprites extracted from the game CASC>
- Host/Browse tabs (controller/panel/stash/v2/stashtabs): the Cathedral settings tabs, same size and states.
- Square buttons and the selected Difficulty frame: the game's own face and icon, the gold bevel replaced by dark iron
  with one clean crimson line (brighter on hover/pressed, dim when disabled).
- Vertical separator (frontend_divider) and input slot end caps: gold recolored along the Divider_Medium crimson ramp."""
import struct,sys,os,hashlib,numpy as np
from PIL import Image
ROOT,NATIVE=sys.argv[1],sys.argv[2]; UI=ROOT+"/files/data/hd/global/ui/"
def load(p):
    b=open(p,'rb').read(); w,h=struct.unpack_from('<II',b,8); n=struct.unpack_from('<I',b,20)[0]
    return b,np.frombuffer(b[40:40+w*h*4],np.uint8).reshape(h,w,4).copy(),n
def frames(px,n):
    e=[round(i*px.shape[1]/n) for i in range(n+1)]; return [px[:,e[i]:e[i+1]] for i in range(n)]
def save(path,b,fr):
    px=np.concatenate(fr,1) if isinstance(fr,list) else fr; W,H=struct.unpack_from('<II',b,8); assert px.shape[:2]==(H,W)
    data=b[:40]+px.astype(np.uint8).tobytes()+b[40+W*H*4:]
    os.makedirs(os.path.dirname(path),exist_ok=True); open(path,'wb').write(data); print(path,hashlib.sha256(data).hexdigest())
def lum(c): return 0.299*c[...,0]+0.587*c[...,1]+0.114*c[...,2]
def src(name,q):
    p=f"{UI}{name}{q}.sprite"; n=f"{NATIVE}/{name}{q}.sprite"
    return n if os.path.exists(n) else p
# 1. Tabs: copy the Cathedral settings tabs (identical size and frame layout).
for q in ("",".lowend"):
    b,_,_=load(f"{UI}controller/panel/stash/v2/stashtabs{q}.sprite"); _,t,_=load(f"{UI}panel/pd2rx/lightning/settings/tabs{q}.sprite")
    save(f"{UI}controller/panel/stash/v2/stashtabs{q}.sprite",b,t)
# 2. Clean crimson line frames.
CRIMSON={0:(150,22,32),1:(205,38,48),2:(70,16,20),3:(225,52,60)}   # normal, hover, disabled, pressed/selected
def state(i,f,F):
    L=[x[...,:3].astype(float).mean() for x in F]; lo,hi=min(L),max(L); v=L[i]
    return 2 if v<lo+0.15*(hi-lo) else (1 if v>lo+0.75*(hi-lo) else 0)
def line_frame(name,band,overlay=False,always=None,degold=False):
    for q in ("",".lowend"):
        b,px,n=load(src(name,q)); out=[]
        for i,f in enumerate(frames(px,n)):
            f=f.copy(); h,w=f.shape[:2]; bw=max(2,round(min(w,h)*band)); lw=max(1,round(min(w,h)*0.035)); inset=max(1,round(min(w,h)*0.02))
            m=np.zeros((h,w),bool); m[:bw]=m[-bw:]=True; m[:,:bw]=m[:,-bw:]=True
            if degold:
                c=f[...,:3].astype(float); mx=c.max(-1); mn=c.min(-1)
                e=2*bw; edge=np.zeros((h,w),bool); edge[:e]=edge[-e:]=True; edge[:,:e]=edge[:,-e:]=True
                gold=edge&(f[...,3]>0)&((mx-mn)/np.maximum(mx,1)>0.22)&(c[...,0]>c[...,2]+28)&(lum(c)>90)
                f[...,:3][gold]=np.repeat((lum(c)*0.45)[...,None],3,-1)[gold].astype(np.uint8)
                if overlay: f[...,3][gold&~m]=0
            if overlay: f[m]=0
            else:
                g=lum(f[...,:3].astype(float))*0.32; f[...,:3][m]=np.repeat(g[...,None],3,-1)[m].astype(np.uint8)
            r=np.zeros((h,w),bool); a,z=inset,inset+lw
            r[a:z,a:w-a]=r[h-z:h-a,a:w-a]=True; r[a:h-a,a:z]=r[a:h-a,w-z:w-a]=True
            col=CRIMSON[always if always is not None else state(i,f,frames(px,n))]
            f[...,:3][r]=col; f[...,3][r]=255; out.append(f)
        save(f"{UI}{name}{q}.sprite",b,out)
for n in ("lobby/joingame/joingame_desecratedbtn","lobby/joingame/joingame_refreshbtn","panel/party/eyebtn"): line_frame(n,0.17)
line_frame("lobby/creategame/creategame_difficultybtn_selected",0.12,always=3,degold=True)
line_frame("lobby/creategame/difficultyselector",0.12,overlay=True,always=3,degold=True)
# 3. Gold lines along the Divider_Medium crimson ramp.
def ramp(q):
    _,dv,_=load(f"{UI}pausemenu/divider_medium{q}.sprite"); ref=dv[dv[...,3]>200][:,:3].astype(float); L=lum(ref); o=np.argsort(L)
    return np.array([c.mean(0) for c in np.array_split(ref[o],64)])
for name in ("frontend/hd/final/frontend_divider","panel/modals/inputslot","lobby/creategame/creategame_textboxes","panel/tooltipborder/tooltipborder"):
    for q in ("",".lowend"):
        b,px,_=load(src(name,q)); c=px[...,:3].astype(float); mx=c.max(-1); mn=c.min(-1)
        warm=(px[...,3]>0)&((mx-mn)/np.maximum(mx,1)>0.18)&(c[...,0]>=c[...,2])
        g=lum(c); lo,hi=np.percentile(g[warm],1),np.percentile(g[warm],99.5)
        idx=np.clip(((g-lo)/max(1e-6,hi-lo)*63).round().astype(int),0,63); R=ramp(q)
        px[...,:3][warm]=np.clip(R[idx][warm],0,255).astype(np.uint8); save(f"{UI}{name}{q}.sprite",b,px)
