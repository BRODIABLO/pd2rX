"""Shift pink rims/glows on front-end icon buttons to Dark Cathedral crimson (hue 355, high saturation)."""
import struct,sys,hashlib,numpy as np
from PIL import Image
ROOT,PREVIEW=sys.argv[1],sys.argv[2] if len(sys.argv)>2 else None
D=ROOT+"/files/data/hd/global/ui/"
NAMES=["ProjectMenu/Create","frontend/hd/final/frontend_delete","frontend/hd/final/frontend_convert","ProjectMenu/Shop_Button","frontend/hd/final/frontend_d2rloader_cog"]
def hsv(c):
    mx=c.max(-1); mn=c.min(-1); d=mx-mn; v=mx; s=np.where(mx>0,d/np.maximum(mx,1e-6),0)
    r,g,b=c[...,0],c[...,1],c[...,2]; dd=np.maximum(d,1e-6)
    h=np.select([mx==r,mx==g],[((g-b)/dd)%6,(b-r)/dd+2],(r-g)/dd+4)/6
    return h,s,v
def rgb(h,s,v):
    i=np.floor(h*6)%6; f=h*6-np.floor(h*6); p=v*(1-s); q=v*(1-f*s); t=v*(1-(1-f)*s)
    return np.stack([np.select([i==k for k in range(6)],x) for x in ([v,q,p,p,t,v],[t,v,v,q,p,p],[p,p,t,v,v,q])],-1)
ims=[]
for n in NAMES:
  for q in ("",".lowend"):
    p=D+n+q+".sprite"; b=open(p,'rb').read(); w,h=struct.unpack_from('<II',b,8)
    px=np.frombuffer(b[40:40+w*h*4],np.uint8).reshape(h,w,4).copy()
    c=px[...,:3].astype(float)/255; H,S,V=hsv(c)
    red=(H<0.08)|(H>0.88)
    wgt=np.clip((S-0.06)/0.16,0,1)*red*(px[...,3]>0)
    S2=np.clip(0.55+S*1.1,0,0.93); V2=V*np.where(S>0.25,0.82,0.92)
    new=rgb(np.full_like(H,0.985),S2,V2)
    out=c*(1-wgt[...,None])+new*wgt[...,None]
    px[...,:3]=np.clip(out*255+0.5,0,255).astype(np.uint8)
    data=b[:40]+px.tobytes()+b[40+w*h*4:]; open(p,'wb').write(data)
    print(n+q, hashlib.sha256(data).hexdigest())
    if not q: ims.append(Image.fromarray(px,'RGBA'))
if PREVIEW:
    W=max(i.width for i in ims); s=Image.new('RGBA',(W,sum(i.height+6 for i in ims)),(20,20,20,255)); y=0
    for i in ims: s.alpha_composite(i,(0,y)); y+=i.height+6
    s.save(PREVIEW)
