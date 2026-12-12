from assetkit.monster3d.review import grid,load,on_ground
from pathlib import Path
from PIL import Image
d=Path('review/1')
rows=[[],[],[]]
for a in range(0,64,8):
 im=load(d/'look_renders'/('unit_x1_d%02d.png'%a))
 print(a,im.getchannel('A').getbbox())
 rows[0].append(on_ground(im))
 rows[1].append(im.getchannel('A').convert('RGB'))
 rows[2].append(on_ground(load(d/'look_renders'/('native_x1_d%02d.png'%a))))
grid(rows,['Warlord 1x','Coverage','Native 1x'],[str(a) for a in range(0,64,8)]).save(d/'silhouette.png')
