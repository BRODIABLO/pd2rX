import bpy,numpy as np
me=bpy.data.objects['Warlord'].data
for m in me.materials:print(m.name,[(n.name,n.image.filepath) for n in m.node_tree.nodes if n.type=='TEX_IMAGE'])
np.savez('survey.npz',v=[v.co[:] for v in me.vertices],f=[p.vertices[:] for p in me.polygons],m=[p.material_index for p in me.polygons],uv=[l.uv[:] for l in me.uv_layers.active.data])
