from pathlib import Path
import json
import numpy as np
W=Path(__file__).resolve().parents[1]
rig=json.loads((W/'rig.json').read_text())
anchors={'cog':(0,0,4.18),'pelvis':(0,0,4.18),'spine_01':(0,0,4.35),'spine_02':(0,-.08,4.81),'chest':(0,-.16,5.26),'neck':(0,-.2,5.96),'head':(0,-.23,6.11)}
for s,k in [('R',-1),('L',1)]:
    for n,(x,y,z) in dict(Thigh=(.52,0,4.06),Calf=(.81,-.2,2.57),Foot=(.94,.02,.56),Ball=(1,-.59,.18),Clavicle=(.23,-.05,5.68),UpperArm=(.85,-.05,5.49),ForeArm=(1.21,-.09,4.78),Wrist=((1.62,-.32,3.99) if k<0 else (1.51,-.91,4.24))).items():
        anchors[s+'_'+n]=(k*x,y,z)
offset=[]
for b in rig['bones']:
    w=np.array(b['world']);delta=offset[b['parent']] if b['parent']>=0 else np.zeros(3)
    if b['name'] in anchors:
        x,y,z=anchors[b['name']];delta=np.array([x,z,-y])-w[:3,3]
    offset.append(delta);w[:3,3]+=delta;b['world']=w.tolist()
(W/'fit_rig.json').write_text(json.dumps(rig))
