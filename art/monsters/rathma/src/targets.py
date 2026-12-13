from PIL import Image
from pathlib import Path
d=Path('review/3')
for j,keys in enumerate(['neutral0 walk4 attack12 attack14 skill16','skill23 skill25 skill35 death9 dead0','death5 death11 death13 death15 death19']):
 a=Image.new('RGB',(3000,1470),'#212126')
 for i,k in enumerate(keys.split()):
  n=next(n for n in ('neutral','walk','attack1','skill1','skill2','skill3','death','dead') if k.startswith(n))
  for r,f in enumerate((0,16,40)):
   im=Image.open(d/('r_'+n)/('f%02d_d%02d.png'%(int(k[len(n):]),f))).convert('RGBA')
   im=im.crop(im.getbbox());a.paste(im,(600*i+(600-im.width)//2,r*490+(490-im.height)//2),im)
 a.save(d/('target%d.png'%j))
