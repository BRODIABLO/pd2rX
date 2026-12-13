import json, numpy as np
from pathlib import Path
from PIL import Image,ImageSequence
from assetkit.monster3d import run,review
from assetkit.view import gr2
w=Path.cwd()
mon=json.loads(Path('monster.json').read_text())
p=next(l.split(': ',1)[1] for l in Path('brief.md').read_text(encoding='utf8').splitlines() if l.startswith('project: '))
for name in ['rathmaBone','rathmaBoneClone']:
 spec,files=run.load_spec(dict(project=p,name=name,donor='mephisto',size='1.0',absent='wing, tail, leg'))
 assert spec['modes']==mon['modes'] and spec['token']=='$1' and spec['legacy']['wclass']=='hth'
 print(name,spec['token'],spec['legacy'],len(files))
d=Path('stage/overlay')/mon['folder']
c=gr2.load_clips((d/'animation/combined.animations').read_bytes())
plan,notes=review.resolve_clips(mon['folder']+'.json',['stage/overlay','../cache/casc/95032'],review.clip_plan('monster.json'))
assert not notes,notes
for mode,n,t in plan:
 assert abs(c[n].duration-t[-1])<.0001
 im=Image.open('review/3/'+n+'.gif')
 ms=sum(f.info['duration'] for f in ImageSequence.Iterator(im))
 assert abs(ms-t[-1]*1000)<6
 print(mode,n,len(t)-1,mon['modes'][mode].get('events',{}),round(c[n].duration,5),ms,Image.open('review/3/'+n+'_grid.png').size)
for n in ['neutral','walk','dead']:
 q=np.load('export/clip_'+n+'.npz')
 for f in ['quat','pos']:assert np.allclose(q[f][0],q[f][-1],atol=1e-5)
for f in ['quat','pos']:assert np.allclose(np.load('export/clip_dead.npz')[f][0],np.load('export/clip_death.npz')[f][-5],atol=1e-5)
print('exact loop and corpse endpoints')
for stem in ['torso','glow_s0','glow_s1']:
 assert len(list(d.rglob(stem+'_lod*.model')))==5
vfx=json.loads(Path('vfx/flame.json').read_text())
assert len(vfx)==12
print('15 staged models and 12 fire attachments')
