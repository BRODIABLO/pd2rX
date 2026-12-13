import json
from pathlib import Path
from corpse import bind_corpse
from assetkit.formats import d2r_model as dm,d2r_mesh
D=Path('stage/overlay/hd/character/enemy/rathmabone')
path=D/'animation/combined.animations'
report=Path('stage/author.json');rep=json.loads(report.read_text())
g=dm.Gr2File.read(path.read_bytes());t=dm.parse_tree(g)
hosts={n:q['from'] for n,q in rep['clips'].items() if n.startswith('additive_')}
assert set(hosts.values())=={'skill1','skill2','skill3'}
for a in t['Animations']:
 n=a['Name']
 if n in hosts:
  a['Name']=hosts[n];rep['clips'][hosts[n]]=rep['clips'].pop(n)
 if n in ('gethit','knockback'):
  a['Duration']=.16
  # Tracks must be authored at 160 ms by the export spec as well.
  assert rep['clips'][n]['length']==.16
t['Animations'].sort(key=lambda x:x['Name'])
d2r_mesh.write_model(g,t,path)
report.write_text(json.dumps(rep,indent=1))
sm=next(D.glob('*state_machine.json'));s=json.loads(sm.read_text())
bind_corpse(s, json.loads(Path('monster.json').read_text()), t['Animations'])
s['states']=[a for a in s['states'] if a['modeId']!=100]
ids={a['stateId'] for a in s['states']}
s['transitions']=[a for a in s['transitions'] if a['from'] in ids]
for a in s['transitions']:a['settings']=[q for q in a['settings'] if q['to'] in ids]
for a in s['states']:
 b=a['animationBindings']['hth']
 subst={**hosts,'skill4':'neutral','run':'walk','block':'gethit','attack2':'attack1','cast':'skill2'}
 a['animationBindings']['hth']=['neutral']*len(b) if a['modeId']==14 else [subst.get(k,k) for k in b]
 print(a['_name'],a['skillIndex'],a['animationBindings'])
 assert set(a['animationBindings']['hth'])<=rep['clips'].keys()
s['animations']=[a for a in s['animations'] if a['name'] in rep['clips']]
s['dependencies']['animations']=[{'path':a['filename']} for a in s['animations']]
sm.write_text(json.dumps(s,indent=1))
