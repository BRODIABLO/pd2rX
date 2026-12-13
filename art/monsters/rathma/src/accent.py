from PIL import Image
import numpy as np
v,u=np.mgrid[0:512,0:512]/512
rng=np.random.default_rng(3264)
grain=rng.normal(0,1,u.shape)
silk=161+13*np.sin(np.pi*v)+14*np.sin(165*u+5*np.cos(v*8))+9*np.sin(365*u+9*np.sin(v*6))+3*grain+16*np.sin(38*u)
metal=184+30*np.sin(142*u)+6*grain+19*np.cos(61*v)
gold=u>.61
c=np.where(gold[...,None],metal[...,None]*[1.22,1.02,.74],silk[...,None]*[1.05,1.02,1.0])
o=np.stack([224+grain*4,np.where(gold,113,171)+grain*6,np.where(gold,124,2)],2)
lining=(u>.591)&(u<.628)
c[lining]=(49+8*np.sin(930*u[lining]+3*v[lining])+grain[lining]*3)[:,None]*[1,1.01,1.12]
o[lining]=[190,195,0]
for k,p in [('albedo',c),('orm',o)]:Image.fromarray(p.clip(0,255).astype('uint8')).save('parts/accents_'+k+'.png')
