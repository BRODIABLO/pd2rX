from pathlib import Path
import json,numpy as np
from assetkit.formats import dcc,cof
from assetkit.monster3d.author import palette
base=Path('stage/data/global/monsters/$1')
dt=dcc.decode((base/'tr/$1trlitdthth.dcc').read_bytes())
out=[];boxes=[]
for *_,frames in dt:
 x,y,w,h,p=frames[-1]
 l=(x-min(f[0] for f in frames))%4;t=(y-min(f[1] for f in frames))%4
 a=np.pad(np.frombuffer(p,np.uint8).reshape(h,w),((t,0),(l,0)))
 out.append([(x-l,y-t,w+l,h+t,a.tobytes())]);boxes.append([x-l,x+w,y-t,y+h])
stats={};blob=dcc.encode(out,palette('act1').tolist(),stats)
b=[fn(c) for c,fn in zip(zip(*boxes),(min,max,min,max))]
(base/'tr/$1trlitddhth.dcc').write_bytes(blob)
(base/'cof/$1ddhth.cof').write_bytes(cof.write_cof(1,8,256,b,[('tr','hth')],{}))
p=Path('stage/data/legacy_rathmaBone.json');j=json.loads(p.read_text());j['DD'].update(box=b,dcc_bytes=len(blob),cells_reduced=stats.get('reduced',0));p.write_text(json.dumps(j,indent=1))
print(j['DD'])
