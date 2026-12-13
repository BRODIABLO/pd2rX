from PIL import Image
from pathlib import Path
import subprocess,sys
root=Path('stages');render=Path('review/1/look_renders')
notes={'raw':'Uncut overlap. Duplicate head, arms and wafer-thin original crest. Two floating pendants.','seat':'Replaced head, palm studies and curved cathedral. High source still has color seams and white shoulder streaks.','clay':'Continuous neck and wrists. Fine rib and crest detail softens. Added tapered locks, suspension and center vial.','bake':'Normals recover fine grooves. AO still mottled on hair and throat under diagnostic light.','paint':'Pale hair, muted skin, brighter trim. Some light patches at collar. Blue emission separate.','x4':'Neutral game rig. Vial chains and finger spaces narrow. Glow layers only, see separate FX simulation.','x1':'Nearest-neighbor enlargement. Small ornament and eye detail merge. Arch windows and outstretched hands read.'}
for n,note in notes.items():
 d=root/n;d.mkdir(exist_ok=True);(d/'note.txt').write_text(note)
 if not n.startswith('x'):continue
 for name,num in zip(['front','quarter','side','back'],[0,8,16,32]):
  im=Image.open(render/('unit_'+n+'_d%02d.png'%num)).convert('RGBA')
  box=im.getbbox();print(n,name,box)
  im=im.crop(box)
  if n=='x1':im=im.resize((im.width*4,im.height*4),Image.Resampling.NEAREST)
  page=Image.new('RGBA',(im.height,im.height));page.paste(im,((im.height-im.width)//2,0));page.save(d/(name+'.png'))
  for k,x,y,w in {'front':[('head',.5,.32,.19),('chest',.5,.445,.215),('armR',.14,.54,.22),('armL',.86,.54,.22),('belt',.5,.615,.17)],'side':[('profile',.51,.32,.28)],'back':[('rear',.5,.28,.39)]}.get(name,[]):
   a,b=x*im.width,y*im.height;r=w*im.height/2
   im.crop((int(a-r),int(b-r),int(a+r),int(b+r))).save(d/(k+'.png'))
subprocess.run([sys.executable,'-m','assetkit.monster3d','review','stages','--work','.','--round','1','--cell','196',*[str(root/n) for n in notes]],check=True)
