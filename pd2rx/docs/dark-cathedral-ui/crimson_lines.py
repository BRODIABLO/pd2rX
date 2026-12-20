"""Map R16's gray ornament/separator pixels onto the Divider_Medium crimson ramp by luminance rank. Alpha and header unchanged. Writes only to OUT."""
import struct,sys,os,hashlib,json,numpy as np
W,OUT=sys.argv[1:3]
U="files/data/hd/global/ui/"; C=U+"panel/pd2rx/collection/unified/"
def split(b):
    w,h=struct.unpack_from('<II',b,8); return b[:40],np.frombuffer(b[40:40+w*h*4],np.uint8).reshape(h,w,4).copy(),b[40+w*h*4:]
lum=lambda a:(0.299*a[...,0]+0.587*a[...,1]+0.114*a[...,2])
rec={}
for q in ("",".lowend"):
    _,dv,_=split(open(W+"/"+U+"pausemenu/divider_medium"+q+".sprite",'rb').read())
    ref=dv[dv[...,3]>200][:,:3].astype(float); L=lum(ref); order=np.argsort(L); L=L[order]; ref=ref[order]
    # smooth ramp: 256 luminance bins -> mean colour
    bins=np.linspace(L.min(),L.max(),65); ramp=[]
    for i in range(64):
        m=(L>=bins[i])&(L<=bins[i+1]); ramp.append(ref[m].mean(0) if m.any() else (ramp[-1] if ramp else ref[0]))
    ramp=np.array(ramp)
    for n in ["ornaments","materials/separators"]:
        p=C+n+q+".sprite"; hdr,px,tail=split(open(W+"/"+p,'rb').read())
        vis=px[...,3]>0; g=lum(px[...,:3].astype(float))
        gv=g[vis]; lo,hi=np.percentile(gv,1),np.percentile(gv,99.5)
        t=np.clip((g-lo)/max(1e-6,hi-lo),0,1)          # rank of the gray within this art
        idx=np.clip((t*63).round().astype(int),0,63)
        col=ramp[idx]
        out=px.copy(); out[...,:3][vis]=np.clip(col[vis],0,255).astype(np.uint8)
        data=hdr+out.tobytes()+tail; assert len(data)==len(hdr)+px.nbytes+len(tail)
        o=OUT+"/"+p; os.makedirs(os.path.dirname(o),exist_ok=True); open(o,'wb').write(data)
        rec[p]=hashlib.sha256(data).hexdigest(); print(p.split("unified/")[1].ljust(34),rec[p][:12])
json.dump(rec,open(OUT+"/crimson-sha256.json","w"),indent=2)
