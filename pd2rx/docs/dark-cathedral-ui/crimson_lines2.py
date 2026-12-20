"""R21-round crimson pass: Materials titles/craft/navigation (whole sprite) and the vendor
name separator (box only, brightness-weighted). Ramp = Divider_Medium opaque pixels by luminance.
Alpha and header unchanged. Writes only to OUT."""
import struct,sys,os,hashlib,json,numpy as np
W,OUT=sys.argv[1:3]
U="files/data/hd/global/ui/"; C=U+"panel/pd2rx/collection/unified/"
def split(b):
    w,h=struct.unpack_from('<II',b,8); return b[:40],np.frombuffer(b[40:40+w*h*4],np.uint8).reshape(h,w,4).copy(),b[40+w*h*4:]
lum=lambda a:(0.299*a[...,0]+0.587*a[...,1]+0.114*a[...,2])
rec={}
for q in ("",".lowend"):
    _,dv,_=split(open(W+"/"+U+"pausemenu/divider_medium"+q+".sprite",'rb').read())
    ref=dv[dv[...,3]>200][:,:3].astype(float); L=lum(ref); o=np.argsort(L); L=L[o]; ref=ref[o]
    bins=np.linspace(L.min(),L.max(),65); ramp=[]
    for i in range(64):
        m=(L>=bins[i])&(L<=bins[i+1]); ramp.append(ref[m].mean(0) if m.any() else (ramp[-1] if ramp else ref[0]))
    ramp=np.array(ramp)
    def write(p,data):
        o=OUT+"/"+p; os.makedirs(os.path.dirname(o),exist_ok=True); open(o,'wb').write(data)
        rec[p]=hashlib.sha256(data).hexdigest(); print(p.split("/ui/")[1].ljust(52),rec[p][:12])
    for n in ["materials/titles","materials/craft","materials/navigation"]:
        p=C+n+q+".sprite"; hdr,px,tail=split(open(W+"/"+p,'rb').read())
        vis=px[...,3]>0; g=lum(px[...,:3].astype(float)); gv=g[vis]
        lo,hi=np.percentile(gv,1),np.percentile(gv,99.5)
        idx=np.clip((np.clip((g-lo)/max(1e-6,hi-lo),0,1)*63).round().astype(int),0,63)
        out=px.copy(); out[...,:3][vis]=np.clip(ramp[idx][vis],0,255).astype(np.uint8)
        write(p,hdr+out.tobytes()+tail)
    s=1 if q=="" else 0.5
    y0,y1,x0,x1=[int(round(v*s)) for v in (126,148,26,1136)]
    for n in ["panel/vendors/vendorshop_bg","panel/vendors/vendorforge_bg"]:
        p=U+n+q+".sprite"; hdr,px,tail=split(open(W+"/"+p,'rb').read())
        box=px[y0:y1,x0:x1].astype(float); g=lum(box[...,:3])
        stone=np.median(np.concatenate([lum(px[y0-6:y0,x0:x1,:3].astype(float)).ravel(),lum(px[y1:y1+6,x0:x1,:3].astype(float)).ravel()]))
        sat=box[...,:3].max(-1)-box[...,:3].min(-1)
        wgt=np.clip((g-stone-8)/30,0,1)*(sat<40)
        sel=wgt>0; gv=g[sel]; lo,hi=np.percentile(gv,1),np.percentile(gv,99.5)
        idx=np.clip((np.clip((g-lo)/max(1e-6,hi-lo),0,1)*63).round().astype(int),0,63)
        col=ramp[idx]; mix=box[...,:3]*(1-wgt[...,None])+col*wgt[...,None]
        out=px.copy(); out[y0:y1,x0:x1,:3]=np.clip(mix,0,255).astype(np.uint8)
        print("   changed px:",int(sel.sum()),"stone lum",round(float(stone),1))
        write(p,hdr+out.tobytes()+tail)
json.dump(rec,open(OUT+"/crimson2-sha256.json","w"),indent=2)
