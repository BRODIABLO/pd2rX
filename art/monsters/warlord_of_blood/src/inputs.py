from assetkit.monster3d.gen.crop import crop_rgba
from PIL import Image
for name,thr in zip('front head sword shield hands feet'.split(),[38,47,40,46,45,42]):
    src='concept/'+name+'.png'
    p=crop_rgba(src,(0,0,*Image.open(src).size),'input/'+name+'.png',thr)
    im=Image.open(p)
    print(name,im.getbbox())
