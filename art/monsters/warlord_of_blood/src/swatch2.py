import numpy as np
from PIL import Image
from pathlib import Path
p=Path('parts/hands')
for file,out,colors in [('gilt','gilt',[(49,47,48),(183,139,76),(91,54,35)]),('normal','plate_normal',[(128,128,255)]*3),('giltorm','giltorm',[(233,125,83),(239,108,172),(223,175,0)])]:
 im=np.array(Image.open(p/(file+'.png')))
 for (x,y),c in zip([(1825,275),(1075,925),(1725,1075)],colors):
    noise=np.random.default_rng(3263).normal(0,4,(40,40,1)) if file=='gilt' else 0
    im[y-20:y+20,x-20:x+20,:3]=np.clip(np.array(c)+noise,0,255)
 Image.fromarray(im).save(p/(out+'.png'))
