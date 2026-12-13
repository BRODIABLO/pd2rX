# Stage renders of the four texture-set game meshes together, same cameras as assemble_bl.py.
#   blender -b -P src/lows_bl.py -- <stage> [clay|colour|lit]   (colour: parts/<set>/albedo.png if present)
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from views import *
stage, mode = sys.argv[-2], sys.argv[-1]
for _o in list(bpy.data.objects): bpy.data.objects.remove(_o)
SETS = ['body', 'head', 'spine', 'hands']
for n in SETS:
    with bpy.data.libraries.load(str(W / 'parts' / n / 'part.blend')) as (a, b): b.objects = ['low_' + n]
    o = b.objects[0]; sc.collection.objects.link(o)
    alb = W / 'parts' / n / ('calibrated.png' if (W / 'parts' / n / 'calibrated.png').exists() else 'albedo.png')
    if mode != 'clay' and alb.exists():
        m = bpy.data.materials.new(n + '_view'); m.use_nodes = True; nt = m.node_tree
        t = nt.nodes.new('ShaderNodeTexImage'); t.image = bpy.data.images.load(str(alb))
        nt.links.new(t.outputs[0], nt.nodes['Principled BSDF'].inputs['Base Color']); nt.nodes.active = t
        o.data.materials.clear(); o.data.materials.append(m)
camera()
for view, a in angles.items():
    render(stage, (0, 0, 7.6), 16.2, view, a, 'clay' if mode == 'clay' else 'colour', 1024)
for name, tgt, w, a in [('head', (0, -0.3, 11.6), 3.0, 0), ('headside', (0, 0, 11.6), 3.6, 90), ('chest', (0, 0, 10.0), 4.5, 0),
                        ('backup', (0, 0, 11.0), 6.5, 180), ('handR', (-2.6, -0.3, 7.9), 2.2, 0), ('handL', (2.6, -0.3, 7.9), 2.2, 0),
                        ('quarterup', (0, 0, 11.0), 6.5, 35)]:
    render(stage, tgt, w, name, a, 'clay' if mode == 'clay' else 'colour', 640)
