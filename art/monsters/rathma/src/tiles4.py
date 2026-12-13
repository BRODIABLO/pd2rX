from PIL import Image
from pathlib import Path
import json
D=Path('review/4')
for p in [*D.glob('*grid.png'),D/'look.png']:
 im=Image.open(p);print(p,im.size)
 im.thumbnail((1800,1000));im.save(D/('mini_'+p.name))
for n,fs in [('attack1',[3,4,5,6]),('skill1',[5,6,7,8]),('death',[9,11,13,14,16,19]),('dead',[0])]:
 for f in [0,16,40]:
  ims=[]
  for i in fs:
   im=Image.open(D/f'r_{n}/f{i:02}_d{f:02}.png');ims.append(im.crop(im.getbbox()))
  out=Image.new('RGB',(sum(i.width+8 for i in ims),max(i.height for i in ims)+10),'#29292c')
  x=4
  for im in ims:out.paste(im,(x,out.height-im.height-5),im);x+=im.width+8
  out.save(D/f'{n}{f}.png')
