import bpy,json,ast
from pathlib import Path
from mathutils import Vector
from bpy_extras.object_utils import world_to_camera_view
W=Path(__file__).resolve().parents[1]
src=(W/'src/emitters.py').read_text()
anchors=ast.literal_eval(src.split('targets=')[1].split('EMITTERS=')[0])
anchors+=[('eye'+str(s),'head',(s*.185,11.44,.78),.1) for s in [-1,1]]
rig=bpy.data.objects['rig']
bpy.context.scene.eevee.taa_render_samples=4
def capture(sc,*args):
 path=Path(sc.render.filepath)
 def project(b,xyz):
  x,z,ny=xyz
  p=rig.matrix_world @ rig.pose.bones[b].matrix @ rig.data.bones[b].matrix_local.inverted() @ Vector((x,-ny,z))
  u,v,d=world_to_camera_view(sc,sc.camera,p)
  return [u*sc.render.resolution_x,(1-v)*sc.render.resolution_y,d]
 pts={n:project(('R_spike_01' if x[0]<0 else 'L_spike_01') if x[1]>12 else b,x) for n,b,x,_ in anchors}
 path.with_suffix('.json').write_text(json.dumps(pts))
bpy.app.handlers.render_pre.append(capture)
