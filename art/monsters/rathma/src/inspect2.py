import sys,math
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from views import *
stage=sys.argv[-1]
if stage=='raw':
 code=(W/'src/carve.py').read_text().split('for o in [body,sp]:')[0].replace('if drop.any() or side==1:', 'drop[:]=False\n if side==1:')
 exec(code)
if stage=='seat':
 src=(W/'src/slender.py').read_text().split('for name in [')[0]
 exec(src)
 me=bpy.data.objects['figure'].data
 v=np.empty(len(me.vertices)*3,'f');me.vertices.foreach_get('co',v);thin(v.reshape(-1,3));me.vertices.foreach_set('co',v);me.update()
cam=camera()
if stage in ('clay','bake','paint'):
 for o in sc.objects:
  if o.type!='MESH':continue
  for m in o.data.materials:
   nt=m.node_tree;bs=next(n for n in nt.nodes if n.type=='BSDF_PRINCIPLED')
   nt.nodes.active=bs.inputs['Base Color'].links[0].from_node
   if stage=='bake':
    orm=nt.nodes.get('orm');sep=nt.nodes.new('ShaderNodeSeparateColor');nt.links.new(orm.outputs[0],sep.inputs[0])
    nt.links.new(sep.outputs[0],bs.inputs['Base Color'])
    for k in ['Metallic','Roughness']:
     for l in list(bs.inputs[k].links):nt.links.remove(l)
    bs.inputs['Metallic'].default_value=0;bs.inputs['Roughness'].default_value=.77
if stage=='bake':
 sc.render.engine='CYCLES';sc.cycles.samples=10;sc.cycles.max_bounces=1;sc.cycles.use_denoising=True
 sc.world.use_nodes=True;sc.world.node_tree.nodes.get('Background').inputs[0].default_value=(.06,.06,.07,1);sc.world.node_tree.nodes.get('Background').inputs[1].default_value=1
 for xyz,p in [((-4,-7,15),850),((6,-3,9),400),((1,5,14),960),((-3,-4,4),330)]:
  l=bpy.data.lights.new('soft','AREA');l.energy=p*.30;l.shape='DISK';l.size=5
  lamp=bpy.data.objects.new('soft',l);sc.collection.objects.link(lamp);lamp.location=xyz;lamp.rotation_euler=(Vector((0,0,8))-lamp.location).to_track_quat('-Z','Y').to_euler()
mode='clay' if stage=='clay' else 'colour'
for v,a in angles.items():render('../review/2/'+stage,(0,0,7.6),16.2,v,a,mode,640)
for v,t,w,a in [('head',(0,-.3,11.06),3.5,0),('profile',(0,0,11),4.6,90),('rear',(0,0,11.6),7.3,159),('armR',(-2.46,-.3,7.75),2.7,0),('armL',(2.46,-.3,7.75),2.7,0),('chest',(0,0,9.6),4.2,0),('belt',(0,-.6,6.93),2.8,7)]:render('../review/2/'+stage,t,w,v,a,mode,448)
