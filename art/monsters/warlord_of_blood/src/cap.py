# Rear defence for the generated hollow visor, under its cheek flanges.
import bpy,math
def close_mask(hi):
    rings=[(-.267,.083,.094),(-.23,.101,.104),(-.21,.108,.115),(-.204,.108,.115),(-.201,.104,.112),(-.14,.107,.125),(-.095,.109,.13),(-.09,.111,.132),(-.083,.111,.132),(-.08,.108,.129),(-.04,.105,.123),(.005,.095,.109),(.035,.075,.082),(.052,.052,.06),(.063,.022,.03),(.064,.002,.003)]
    vs=[];fs=[];ids=[]
    for j,(z,r,d) in enumerate(rings):
        for i in range(64):
            a=i*math.pi/32;flute=1+.026*math.cos(12*a)
            vs.append((r*math.sin(a)*flute,.065+d*math.cos(a)*flute*(.67 if math.cos(a)<0 else 1),z))
            if j:
                u=(j-1)*64+i;v=(j-1)*64+(i+1)%64
                fs.append((v,u,u+64,v+64));ids.append(int(j in [3,8] or i in [0,63]))
    me=bpy.data.meshes.new('nape');me.from_pydata(vs,[],fs);me.update()
    o=bpy.data.objects.new('nape',me);bpy.context.scene.collection.objects.link(o)
    for name,c in [('iron',(.021,.016,.017,1)),('trim',(.32,.148,.052,1))]:
        m=bpy.data.materials.new(name);m.use_nodes=True
        bs=m.node_tree.nodes.get('Principled BSDF');bs.inputs['Base Color'].default_value=c;bs.inputs['Metallic'].default_value=.84;bs.inputs['Roughness'].default_value=.48
        me.materials.append(m)
    for p,i in zip(me.polygons,ids):p.material_index=i;p.use_smooth=True
    bpy.ops.object.select_all(action='DESELECT');hi.select_set(True);o.select_set(True);bpy.context.view_layer.objects.active=hi;bpy.ops.object.join()
