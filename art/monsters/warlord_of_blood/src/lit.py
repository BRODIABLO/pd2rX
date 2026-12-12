import sys,math
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from views import *
o=bpy.data.collections['LOD0'].objects[0]
cam=camera()
sc.render.engine='CYCLES';sc.cycles.samples=5;sc.cycles.max_bounces=1;sc.cycles.use_denoising=True
prefs=bpy.context.preferences.addons['cycles'].preferences;prefs.compute_device_type='OPTIX';prefs.get_devices()
for d in prefs.devices:d.use=d.type=='OPTIX'
sc.cycles.device='GPU'
sc.world.use_nodes=True;sc.world.node_tree.nodes['Background'].inputs['Color'].default_value=(.036,.03,.031,1)
for i,(p,power,c) in enumerate([((-5,-5,10),920,(1,.89,.77)),((4,-4,7),580,(.73,.84,1)),((1,3,9),1250,(1,.88,.72))]):
    l=bpy.data.lights.new(str(i),'AREA');l.energy=power;l.color=c;l.shape='DISK';l.size=5
    ob=bpy.data.objects.new(str(i),l);sc.collection.objects.link(ob);ob.location=p;ob.rotation_euler=(Vector((0,0,4))-ob.location).to_track_quat('-Z','Y').to_euler()
for mode in ['material','baked']:
    for m in o.data.materials:
        nt=m.node_tree;bs=next(n for n in nt.nodes if n.type=='BSDF_PRINCIPLED')
        split=nt.nodes.new('ShaderNodeSeparateColor');nt.links.new(nt.nodes['orm'].outputs[0],split.inputs[0])
        mix=nt.nodes.new('ShaderNodeMixRGB');mix.blend_type='MULTIPLY';mix.inputs[0].default_value=1
        if mode=='material':
            nt.links.new(bs.inputs['Base Color'].links[0].from_socket,mix.inputs[1]);nt.links.new(split.outputs[2],bs.inputs['Metallic']);nt.links.new(split.outputs[1],bs.inputs['Roughness'])
        else:
            mix.inputs[1].default_value=(.44,.41,.38,1)
            for key,val in [('Metallic',0.),('Roughness',.6)]:
                for link in list(bs.inputs[key].links):nt.links.remove(link)
                bs.inputs[key].default_value=val
        nt.links.new(split.outputs[0],mix.inputs[2]);nt.links.new(mix.outputs[0],bs.inputs['Base Color'])
    for view,a in angles.items():render(mode,(0,0,3.75),8.25,view,a,mode,896)
    for name,p,s in [('head',(0,-.2,6.45),3.3),('chest',(0,0,5.35),3.6),('sword',(-2.3,-.5,2.32),4.55),('grip',(-1.69,-.55,3.68),1.75)]:
        render(mode,p,s,name,0,mode,512)
