"""R16 panel/footer files: R6 inventory-style frame band + R16 interior + crimson Divider_Medium footer line. Writes only to OUT."""
import struct,subprocess,sys,hashlib,os,json,numpy as np
from PIL import Image
W,R16,OUT=sys.argv[1:4]
U="files/data/hd/global/ui/"; C=U+"panel/pd2rx/collection/unified/"
def g(p): return subprocess.run(["git","-C",W,"show",f"origin/main:{p}"],capture_output=True,check=True).stdout
def split(b):
    w,h=struct.unpack_from('<II',b,8); return b[:40],np.frombuffer(b[40:40+w*h*4],np.uint8).reshape(h,w,4).copy(),b[40+w*h*4:]
# per quality: frame band, old-line box in footer coords (y0,y1,x0,x1), stone source offset, divider rect
Q={"":dict(band=34,erase=(20,32,110,1642),off=24,x=116,w=1520,yc=26),
   ".lowend":dict(band=18,erase=(9,17,55,821),off=12,x=58,w=760,yc=13)}
rec={}
for q,c in Q.items():
    _,main,_=split(g(C+"backing"+q+".sprite")); _,r6,_=split(open(W+"/"+C+"backing"+q+".sprite",'rb').read())
    h,w=main.shape[:2]; yy,xx=np.mgrid[0:h,0:w]; frame=np.minimum.reduce([yy,xx,h-1-yy,w-1-xx])<c["band"]
    _,dv,_=split(open(W+"/"+U+"pausemenu/divider_medium"+q+".sprite",'rb').read())
    div=Image.fromarray(dv).resize((c["w"],dv.shape[0]),Image.LANCZOS)
    for n in ["backing","storage","personal-shared","maps","footer-storage","footer-backing"]:
        p=C+n+q+".sprite"; b16=open(R16+"/"+p,'rb').read(); h16,r16,t16=split(b16)
        fh=r16.shape[0]; top=h-fh
        out=r16.copy(); m=frame[top:]; out[m]=r6[top:][m]
        # footer line sits at the same place in footer files and in the panel files' bottom strip
        fy=h-Q[q].get("fh",0)
        footer_h={"":234,".lowend":117}[q]; base=fh-footer_h   # row where the footer strip starts in this file
        y0,y1,x0,x1=c["erase"]; o=c["off"]
        out[base+y0:base+y1,x0:x1,:3]=out[base+y0+o:base+y1+o,x0:x1,:3]
        im=Image.fromarray(out); im.alpha_composite(div,(c["x"],base+c["yc"]-div.height//2)); res=np.array(im)
        res[...,3]=r16[...,3]   # keep native alpha exactly
        data=h16+res.tobytes()+t16; assert len(data)==len(b16) and data[:40]==b16[:40]
        os.makedirs(os.path.dirname(OUT+"/"+p),exist_ok=True); open(OUT+"/"+p,'wb').write(data)
        rec[p]=hashlib.sha256(data).hexdigest(); print(p.split("unified/")[1].ljust(30),rec[p][:12])
json.dump(rec,open(OUT+"/fixed-sha256.json","w"),indent=2)
