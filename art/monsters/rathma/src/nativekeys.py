from assetkit.monster3d import review as r
from PIL import Image
from pathlib import Path
d=Path('src/nativekeys');d.mkdir(exist_ok=True)
ls=dict(neutral=2.13,walk=2.13,attack1=1.06,attack2=1.33,cast=1,gethit=.63,death=1.66,dead=.033)
r.run_all([r.render_cmd('hd/character/enemy/mephisto.json',['../cache/casc/95032'],d,n+str(i),[8],n,L*i/5,1,'320x320') for n,L in ls.items() for i in range(5)])
a=Image.new('RGB',(1000,1600),'#242427')
for j,n in enumerate(ls):
 for i in range(5):
  im=Image.open(d/(n+str(i)+'_d08.png')).convert('RGBA');im=im.crop(im.getbbox());im.thumbnail((200,200));a.paste(im,(i*200,j*200),im)
a.save(d/'sample.jpg',quality=92)
