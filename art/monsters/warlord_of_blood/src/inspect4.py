from PIL import Image
from pathlib import Path
import json
root=Path('review/4')
targets={'neutral':[4],'walk':[7,0,1,3,4],'attack1':[8,9,10,11,12],'gethit':[1,4],'skill1':[11],'attack2':[11],'death':[14,15,16,17,18],'dead':[0],'leap_air_attack':[1,7,9,10,11,12],'leap_land':[1,3,5,7],'leap_land_attack':[4,5,6]}
for k,(name,ids) in enumerate(targets.items()):
 cells=[]
 for i in ids:
  for d in ((48,) if len(ids)>2 else (0,48)):
   im=Image.open(root/('r_'+name)/('f%02d_d%02d.png'%(i,d))).convert('RGBA')
   cells.append(im.crop(im.getbbox()))
 out=Image.new('RGB',(sum(im.width+6 for im in cells),max(im.height for im in cells)+6),(32,32,36))
 x=3
 for im in cells:out.paste(im,(x,3),im);x+=im.width+6
 out.save('inspect4_%s.png'%name)
 grid=Image.open(root/(name+'_grid.png'));gif=Image.open(root/(name+'.gif'))
 print(name,grid.size,gif.n_frames,sum((gif.seek(i) or gif.info['duration']) for i in range(gif.n_frames)))
