import bpy,sys,math,numpy as np
from pathlib import Path
from mathutils import Vector
W=Path(__file__).resolve().parents[1]
sc=bpy.context.scene
def select(o):
    bpy.ops.object.select_all(action='DESELECT');o.select_set(True);bpy.context.view_layer.objects.active=o
def read(n):
    bpy.ops.import_scene.gltf(filepath=str(W/'high'/(n+'.tex.glb')))
    o=next(o for o in bpy.context.selected_objects if o.type=='MESH')
    select(o);bpy.ops.object.transform_apply(location=True,rotation=True,scale=True);o.name=n
    v=np.empty(len(o.data.vertices)*3,'f');o.data.vertices.foreach_get('co',v);v=v.reshape(-1,3)
    print('BOUNDS',n,len(v),v.min(0),v.max(0),flush=True)
    np.savez(W/'high'/(n+'.npz'),v=v)
    return o
def camera():
    c=bpy.data.cameras.new('orthographic');c.type='ORTHO';cam=bpy.data.objects.new('cam',c);sc.collection.objects.link(cam);sc.camera=cam
    sc.render.engine='BLENDER_WORKBENCH';sc.render.resolution_percentage=100;sc.display.render_aa='5'
    sc.view_settings.view_transform='Standard';sc.render.film_transparent=False
    sc.world=sc.world or bpy.data.worlds.new('bg');sc.world.color=(.035,.029,.03)
    return cam
def render(folder,target,width,view,angle,mode,size=640):
    cam=sc.camera; a=math.radians(angle);d=Vector((math.sin(a),-math.cos(a),.035))
    cam.location=Vector(target)+d*20;cam.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler();cam.data.ortho_scale=width
    sc.render.resolution_x=sc.render.resolution_y=size
    sh=sc.display.shading;sh.light='FLAT' if mode=='colour' else 'STUDIO';sh.color_type='TEXTURE' if mode=='colour' else 'SINGLE';sh.single_color=(.65,.63,.6)
    sh.show_cavity=mode=='clay';sh.cavity_type='WORLD'
    sc.render.filepath=str(W/'views'/folder/(view+'.png'));bpy.ops.render.render(write_still=True)
def tex(o):
    for m in o.data.materials:
        nt=m.node_tree;bs=next(n for n in nt.nodes if n.type=='BSDF_PRINCIPLED')
        nt.nodes.active=bs.inputs['Base Color'].links[0].from_node
angles=dict(front=0,quarter=45,side=90,back=180)
if __name__=='__main__':
    bpy.ops.wm.read_factory_settings(use_empty=True);sc=bpy.context.scene;camera()
    for n in sys.argv[sys.argv.index('--')+1:]:
        o=read(n);tex(o)
        for mode in ['clay','colour']:
            for view,a in angles.items():render(n+mode,sum((Vector(x) for x in o.bound_box),Vector())/8,max(o.dimensions)*1.08,view,a,mode,768 if n=='front' else 512)
        bpy.data.objects.remove(o,do_unlink=True)
