from pathlib import Path
import json,numpy as np,hashlib
from digits import frame
from PIL import Image
def measure(fn):
 v=np.load('parts/figure/'+fn+'.npz')['v'];t,r,d=frame(v)
 palm=(abs(t-.40)<.05)&(v[:,0]<-2.1)&(abs(r)<.55)
 shaft=(abs(t-.92)<.045)&(v[:,0]<-2.1)&(abs(r)<.55)
 return dict(palm_width=float(np.ptp(r[palm])),palm_depth=float(np.ptp(d[palm])),fan_width=float(np.ptp(r[shaft])))
out=dict(sources={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in Path('high').glob('*.tex.glb')},before=measure('low'),after=measure('fine'),lods=[])
for f in sorted(Path('export').glob('lod*.npz')):
 a=np.load(f)
 assert len(a['pos'])<65536 and a['tris'].max()<len(a['pos'])
 assert np.isfinite(a['pos']).all() and np.allclose(a['weights'].sum(1),1)
 out['lods'].append([len(a['pos']),len(a['tris'])])
root=Path('stage/overlay');u=json.loads((root/'hd/character/enemy/rathmabone.json').read_text())
bones=np.load('export/bind.npz')['names'];fx=[]
for e in u['entities']:
 for c in e['components']:
  if 'targetbone' in c:assert c['targetbone'] in bones
  if c['type'] in ['VfxDefinitionComponent','ObjectEffectDefinitionComponent']:
   p=root/c['filename'].removeprefix('data/');assert p.is_file();fx.append(str(p))
assert len(fx)==14
out['effects']=fx
for k in range(2):
 for i in range(5):assert (root/f'hd/character/enemy/rathmabone/glow_s{k}_lod{i}.model').is_file()
print(out['before'],out['after'],out['lods'])
Path('review/2/audit.json').write_text(json.dumps(out,indent=2))
