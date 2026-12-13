from assetkit.monster3d import s5_stretch as st,review
from assetkit.view import gr2
from pathlib import Path
from types import SimpleNamespace
import numpy as np,json
m,s,c=st.load('stage/overlay')
full=gr2.Skeleton(gr2.load_tree(next(Path('stage/overlay').rglob('*.skeleton')).read_bytes())[1]['Skeletons'][0])
sk=s.rebased(full)
assert sk is not None
st.load=lambda *args:(m,sk,c)
mesh=m[0];e=st.edges(mesh.tris)
ref=gr2.skin(mesh,sk,gr2.pose_at(sk,None,0))[0]
ls=list(json.load(open('monster.json'))['modes'].values())+[dict(clip='gethit',frames=4)]
for mm in ls:
 n=mm['clip'];worst=-1;floor=99
 for i in range(4*mm['frames']):
  t=c[n].duration*i/4/mm['frames']
  v=gr2.skin(mesh,sk,gr2.pose_at(sk,c[n],t))[0];floor=min(floor,v[:,1].min())
  r,p,b=st.edge_lengths(ref,v,e);diff=(p-1.5*r).clip(0)
  if diff.sum()>worst:
   worst=diff.sum();time=t;idx=diff.argmax();lead=e[idx]
   message=(i,round(worst,2),sum(diff>.1),ref[lead].round(3).tolist(),[mesh.bones[mesh.joints[u,0]] for u in lead])
 print(n,message,'floor',round(floor,4),flush=True)
 review.stretch(SimpleNamespace(work='.',round=4,overlay='stage/overlay',folder=None,clip=n,part_bone='',time=time,reference_clip=None,facings='0,16,40'))
