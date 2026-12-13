import json, sys
from pathlib import Path
import numpy as np
from assetkit.formats import d2r_mesh, d2r_texture, hd_particles as hp
from assetkit.monster3d import common, s5_glow
from assetkit.view import casc

W = Path(__file__).resolve().parents[1]
GOLEM = 'data/hd/vfx/particles/character/enemy/firegolem/'
GRADIENTS = ['data/hd/vfx/textures/gradient/T_FX_flame_gradient_07.texture',
             'data/hd/vfx/textures/gradient/T_FX_flame_gradient_09.texture',
             'data/hd/vfx/textures/gradient/FX_T_FireGolemGradientTest.texture']
from scipy.spatial.transform import Rotation
# rest targets in game axes. Crest follows chest, as does the full bone mesh.
targets=[
 ('back','chest',(0,10,-.98),.87),
 ('shoulder_R','R_Clavicle',(-1.09,9.84,-.24),.8),
 ('shoulder_L','L_Clavicle',(1.09,9.84,-.24),.8),
 ('spire','chest',(-1.42,14.63,-1.36),.42),
 ('spire_L','chest',(1.25,12.36,-1.2),.36),
 ('crown','chest',(0,13.44,-1.32),.38),
 ('inner_R','chest',(-.65,13.9,-1.34),.38),
 ('inner_L','chest',(.67,12.93,-1.22),.36),
 ('shoulder_blade_R','chest',(-.78,10.25,-.76),.72),
 ('shoulder_blade_L','chest',(.78,10.25,-.76),.72),
 ('hand_R','R_Wrist',(-2.59,7.36,.45),.36),
 ('hand_L','L_Wrist',(2.59,7.36,.45),.36)]
EMITTERS=[('vfx_rathma_'+n,'vfx_fire_golem_'+('RShoulder' if n.startswith('hand') else 'back')+'_fire',bone) for n,bone,_,_ in targets]
def recolour(data: bytes, grad: str, drop_untinted: bool) -> tuple[bytes, dict]:
    pf = hp.ParticleFile(data)
    n = sum(pf.replace_string(g, grad) for g in GRADIENTS)
    off = []
    if drop_untinted:
        for i, r in enumerate(pf.renderers()):
            tex = {pf.prop_string(p) for p in r.props.values() if p.string is not None}
            if (len(pf.renderers())==26 and i not in (6,13,19,25)) or r.kind == 'light' or not any(grad == t for t in tex):
                pf.set_enabled(r, False); off.append(i)
    return pf.data(), {'gradients_swapped': n, 'renderers_off': off}


def main():
    a = sys.argv[1:]
    out = Path(a[0])
    common.need_monster()
    name, folder = common.NAME, common.FOLDER
    tex_dir, fx_dir = common.MONSTER['vfx_textures'], common.MONSTER['vfx_particles']
    unit_path = out / common.UNIT_JSON
    unit = json.loads(unit_path.read_text(encoding='utf-8'))
    unit['entities'] = [e for e in unit['entities'] if not e['name'].startswith('vfx_rathma_')]
    dep = unit['dependencies']
    report = {}
    grad_rel = '%s/%s_flame_gradient.texture' % (tex_dir, name)
    (out / grad_rel).parent.mkdir(parents=True, exist_ok=True)
    (out / grad_rel).write_bytes((W / 'vfx/rathma_flame_gradient.texture').read_bytes())
    grad = 'data/' + grad_rel
    root = casc.from_site()
    def src(n): return root.find(GOLEM + n + '.particles').read_bytes()
    def write(rel, data):
        (out / rel).parent.mkdir(parents=True, exist_ok=True); (out / rel).write_bytes(data); return 'data/' + rel
    parts = []
    for i, (ent, golem, bone) in enumerate(EMITTERS):
        data, done = recolour(src(golem), grad, True)
        rel = write('%s/%s_%s.particles' % (fx_dir, name, ent.replace('vfx_rathma_', 'fire_')), data)
        unit['entities'].append({'type': 'Entity', 'name': ent, 'id': 4200000010 + i, 'components': [
            {'type': 'VfxDefinitionComponent', 'name': ent + '_VfxDefinition', 'filename': rel, 'hardKillOnDestroy': True},
            {'type': 'EntityAttachmentDefinitionComponent', 'name': ent + '_EntityAttachmentDefinition', 'targetbone': bone}]})
        bind=np.load(W/'export/bind.npz')
        mat=bind['world'][list(bind['names']).index(bone)]
        _,_,pos,size=targets[i]
        # Native sources carry authored spawn offsets in addition to the bind.
        pos=np.array(pos)
        if "Wrist" in bone:
            pos+=[.39,.17,.06]
            size=.68
        elif "shoulder" in ent:
            pos+=[np.sign(pos[0])*.11,-.81,0]
        elif ent.endswith("_back"):
            pos[1]-=.96
        else:
            pos[1]-=1.04
        local=np.linalg.solve(mat[:3,:3],pos-mat[:3,3])
        rot=Rotation.from_matrix(mat[:3,:3]).inv().as_quat()
        unit['entities'][-1]['components'].append(dict(type='TransformDefinitionComponent',name=ent+'_Transform',position=dict(zip('xyz',local.tolist())),scale=dict.fromkeys('xyz',size),orientation=dict(zip('xyzw',rot.tolist())),inheritOnlyPosition=False))
        done.update(local_offset=local.tolist(),target=pos.tolist(),scale=size)
        parts.append(rel); report[ent] = dict(done, source=golem, bone=bone)
    root.close()
    dep['particles'] = [d for d in dep.get('particles', []) if d['path'] not in parts] + [{'path': p} for p in dict.fromkeys(parts)]
    dep['textures'] = [t for t in dep['textures'] if t['path'] != grad] + [{'path': grad}]
    unit_path.write_text(json.dumps(unit, separators=(',', ':')), encoding='utf-8')
    rp = Path(a[a.index('--report') + 1]) if '--report' in a else W / 'vfx/flame.json'
    rp.write_text(json.dumps(report, indent=1), encoding='utf-8')
    print(json.dumps(report, indent=1))


if __name__ == '__main__':
    main()
