import sys
from PIL import Image
k=800/11.2; pre=sys.argv[1]
def ref(path, feet_y, ppu, cx, out_cx):
    im=Image.open(path).convert("RGB"); s=k/ppu
    im=im.resize((int(im.width*s),int(im.height*s)))
    c=Image.new("RGB",(700,800),(40,40,40))
    row0=800-(5.6-4.9)*k
    c.paste(im,(int(out_cx-cx*s),int(row0-feet_y*s)))
    return c
fr=ref("../ref/01_front.webp",1371,140.8,478,350)
sd=ref("../ref/02_side.webp",994,101.3,560,350-1.0*k)
out=Image.new("RGB",(2800,800))
for i,im in enumerate([fr,Image.open(pre+"_front.png").convert("RGB"),sd,Image.open(pre+"_side.png").convert("RGB")]): out.paste(im,(700*i,0))
out.save(pre+"_cmp.png")
