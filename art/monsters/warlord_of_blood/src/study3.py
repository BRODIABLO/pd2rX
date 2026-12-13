from assetkit.view import gr2
from pathlib import Path
from PIL import Image, ImageDraw
import numpy as np
base=Path('../cache/casc/95032/hd/character')
rows=[]
for n,clips in [('enemy/ancientbarb1','neutral walk attack1 attack2 block gethit whirlwind death dead'),('enemy/ancientbarb3','death dead'),('player/barbarian','1hs_additive_shield 1hs_block 1hs_run 1hs_cast 1hs_whirlwind')]:
 d=base/n
 _,sk=gr2.load_meshes((d/('torso_hvy_lod0.model' if n.startswith('player') else 'torso_lod0.model')).read_bytes())
 anim=gr2.load_clips((d/'animation/combined.animations').read_bytes(),sk)
 print(n,sk.names[:25],list(anim)[:16])
 for c in clips.split():
  if c not in anim:print('missing',c);continue
  row=Image.new('RGB',(1100,82),'#1f2024');dr=ImageDraw.Draw(row);dr.text((1,25),n[-5:]+' '+c+'\n%.3fs'%anim[c].duration)
  for i in range(10):
   p=gr2.pose_at(sk,anim[c],anim[c].duration*i/10).worlds[:,:3,3]
   pts=[(204+i*93+7*(x+.68*z),74-8*y+2*z) for x,y,z in p]
   for j,k in enumerate(sk.parent):
    if k>=0 and any(q in sk.names[j].lower() for q in ['spine','head','neck','chest','arm','clav','wrist','foot','calf','thigh','pelvis','ball','weapon_attach']):dr.line([pts[k],pts[j]],'#efa63e' if sk.names[j].lower().startswith('r_') else '#aad3eb',2)
  rows.append(row)
im=Image.new('RGB',(1100,len(rows)*82))
for i,row in enumerate(rows):im.paste(row,(0,i*82))
im.save('study3.png')
