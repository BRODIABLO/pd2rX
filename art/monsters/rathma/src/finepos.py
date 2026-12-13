# Object-space position of each game mesh baked into its UV layout (parts/<set>/pos.npy), for zone masks (after Leoric posbake_bl.py).
import bpy, sys, numpy as np
from pathlib import Path
W = Path(__file__).resolve().parents[1]
for n in sys.argv[sys.argv.index('--') + 1:]:
    bpy.ops.wm.open_mainfile(filepath=str(W / 'parts' / n / 'slender.blend'))
    sc = bpy.context.scene; sc.render.engine = 'CYCLES'; sc.cycles.device = 'CPU'; sc.cycles.samples = 1
    sc.render.bake.use_selected_to_active = False; sc.render.bake.margin = 8
    o = bpy.data.objects['low_' + n]
    mt = bpy.data.materials.new('pos'); mt.use_nodes = True; nt = mt.node_tree
    for x in list(nt.nodes): nt.nodes.remove(x)
    g = nt.nodes.new('ShaderNodeNewGeometry'); e = nt.nodes.new('ShaderNodeEmission'); out = nt.nodes.new('ShaderNodeOutputMaterial')
    nt.links.new(g.outputs['Position'], e.inputs['Color']); nt.links.new(e.outputs['Emission'], out.inputs['Surface'])
    im = bpy.data.images.new(n + '_pos', 2048, 2048, float_buffer=True, alpha=True); im.colorspace_settings.name = 'Non-Color'
    im.generated_color = (0, 0, 0, 0)
    t = nt.nodes.new('ShaderNodeTexImage'); t.image = im; nt.nodes.active = t
    o.data.materials[0] = mt
    for x in list(bpy.data.objects):
        if x != o: x.hide_render = True
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.bake(type='EMIT')
    a = np.array(im.pixels[:], 'f').reshape(2048, 2048, 4)[::-1]   # row 0 = top, as PIL
    np.save(W / 'parts' / n / 'pos.npy', a)
    print('POS', n, (a[..., 3] > 0).mean(), flush=True)
