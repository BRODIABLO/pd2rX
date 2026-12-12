from pathlib import Path
import json
from assetkit.monster3d import review

# Sword and shield are part of the authored torso. Drop Korlic's separate
# axe and the donor's body effects and variant table on every HD rebuild.
unit_path = Path('stage/overlay/hd/character/enemy/warlord_of_blood.json')
unit = json.loads(unit_path.read_text())
donor_components = {'UnitAttachmentComponent', 'ObjectEffectDefinitionComponent', 'VariantDefinitionComponent'}
for entity in unit['entities']:
    entity['components'] = [c for c in entity['components'] if c['type'] not in donor_components]
unit['dependencies']['variantdata'] = []
unit['dependencies']['objecteffects'] = []
encoded = json.dumps(unit, separators=(',', ':'))
assert not any(name in encoded.lower() for name in ('korlic', 'ancientbarb', 'unitattachmentcomponent'))
unit_path.write_text(encoded)

p=next(Path('stage/overlay/hd/character/enemy/warlord_of_blood').glob('*machine.json'))
sm=json.loads(p.read_text());cfg=json.loads(Path('monster.json').read_text());report=json.loads(Path('stage/author.json').read_text())['clips']
states={s['stateId']:s for s in sm['states']}
assert states[2]['_name']=='Walk' and states[2]['animationBindings']['hth']==['walk']
states[2]['modeId']=2
for group in sm['transitions']:
 for item in group['settings']:
  if group['from']>=15 or item['to']>=15:item['crossfadeSeconds']=.045
for i,s in cfg['skills'].items():
 k=s['state'];st=states[k];c=s['clips'][0]
 assert (st['modeId'],st['skillIndex'],st['stepIndex'],st['animationBindings']['hth'])==(14,int(i),0,[c])
 assert report[c]['from']==c and report[c]['samples']>1
 assert all(any(t['to']==k for t in g['settings']) for g in sm['transitions'] if g['from'] in (1,2,4))
 print(i,st['_name'],k,st['loopCount'],c,report[c])
p.write_text(json.dumps(sm,indent=1))
plan,notes=review.resolve_clips('hd/character/enemy/warlord_of_blood.json',['stage/overlay','casc'],review.clip_plan('monster.json'))
for code,c,t in plan:
 print(code,c,len(t)-1,t[-1],report[c])
 assert abs(report[c]['length']-t[-1])<.0001 and report[c]['samples']>1
print(notes)
