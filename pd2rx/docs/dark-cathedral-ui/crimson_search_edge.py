"""Recolor the footer search hover (search_edge) to Dark Cathedral crimson.
Same ramp as pd2rx/docs/dark-cathedral-ui/crimson_lines2.py: Divider_Medium opaque pixels by luminance."""
import struct,sys,os,hashlib,numpy as np
W,OUT=sys.argv[1:3]
U="files/data/hd/global/ui/"; C=U+"panel/pd2rx/collection/unified/"
def split(b):
    w,h=struct.unpack_from('<II',b,8); return b[:40],np.frombuffer(b[40:40+w*h*4],np.uint8).reshape(h,w,4).copy(),b[40+w*h*4:]
lum=lambda a:(0.299*a[...,0]+0.587*a[...,1]+0.114*a[...,2])
for q in ("",".lowend"):
    _,dv,_=split(open(W+"/"+U+"pausemenu/divider_medium"+q+".sprite",'rb').read())
    ref=dv[dv[...,3]>200][:,:3].astype(float); L=lum(ref); o=np.argsort(L); L=L[o]; ref=ref[o]
    bins=np.linspace(L.min(),L.max(),65); ramp=[]
    for i in range(64):
        m=(L>=bins[i])&(L<=bins[i+1]); ramp.append(ref[m].mean(0) if m.any() else (ramp[-1] if ramp else ref[0]))
    ramp=np.array(ramp)
    p=C+"search_edge"+q+".sprite"; hdr,px,tail=split(open(W+"/"+p,'rb').read())
    vis=px[...,3]>0; g=lum(px[...,:3].astype(float)); gv=g[vis]
    lo,hi=np.percentile(gv,1),np.percentile(gv,99.5)
    idx=np.clip((np.clip((g-lo)/max(1e-6,hi-lo),0,1)*63).round().astype(int),0,63)
    out=px.copy(); out[...,:3][vis]=np.clip(ramp[idx][vis],0,255).astype(np.uint8)
    data=hdr+out.tobytes()+tail; o=OUT+"/"+p; os.makedirs(os.path.dirname(o),exist_ok=True); open(o,'wb').write(data)
    print(p, hashlib.sha256(data).hexdigest())
