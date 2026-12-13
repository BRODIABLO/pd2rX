import sys,math,bmesh
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from views import *
from mathutils import Matrix
arm=bpy.data.objects['rig'];pieces=[]
stage=sys.argv[-1] if sys.argv[-1] in ('assembled','raw') else None
def load(n):
    if stage=='raw':
        o=read(n);o.data.transform(Matrix.Scale(7.4,4));pieces.append(o);tex(o);return o
    if stage=='assembled':
        with bpy.data.libraries.load(str(W/'parts'/n/'part.blend')) as (a,b):b.objects=[n]
        o=b.objects[0];sc.collection.objects.link(o);o.hide_set(False);o.hide_render=False
        pieces.append(o);return o
    d=W/'parts'/n
    with bpy.data.libraries.load(str(d/'part.blend')) as (a,b):b.objects=['low_'+n]
    o=b.objects[0];bpy.data.collections['LOD0'].objects.link(o)
    m=o.data.materials[0];m.name=n;nt=m.node_tree
    for node in nt.nodes:
        if node.type=='TEX_IMAGE':
            im=node.image;fn='readable.png' if node.name=='orm' else Path(im.filepath).name
            im.filepath=str(d/fn);im.reload()
    tex(o);pieces.append(o)
    return o
def weight(o,fn):
    if stage:return
    groups={}
    for v in o.data.vertices:
        key=fn(v.co) if callable(fn) else fn
        groups.setdefault(key,[]).append(v.index)
    for k,ids in groups.items():o.vertex_groups.new(name=k).add(ids,1,'REPLACE')
def torso(p):
    x,y,z=p;a=abs(x);s='L_' if x>0 else 'R_'
    if z>3.85 and a>max(.76,.95-(5.2-z)*.18) and z<5.68:return s+('UpperArm' if z>4.78 else 'ForeArm')
    if z>5.45 and a>.55:return s+'UpperArm'
    if z>5:return 'chest'
    if z>4.51:return 'spine_02'
    if z>4.04:return 'pelvis'
    if a<.45 and y<-.4:return 'C_FrontCloth_front_cloth1'
    if y>.38:return 'C_BackCloth_back_cloth1'
    return s+('Thigh' if z>2.57 else 'Calf' if z>.57 else 'Foot')
def position(o,p,s=1,angle=0,axis='Y',origin=(0,0,0)):
    o.data.transform(Matrix.Translation(p)@Matrix.Rotation(math.radians(angle),4,axis)@Matrix.Scale(s/7.4,4)@Matrix.Translation(Vector(origin)*-7.4))
body=load('front');position(body,(0,0,3.71),7.4)
pivot=Vector((1.21,-.09,4.78))
for v in body.data.vertices:
    p=v.co;x,y,z=p
    if x>1.01 and 3.86<z<4.97:
        t=min(1,max(0,(4.97-z)/.35))
        v.co=pivot+Matrix.Rotation(math.radians(-42*t),3,'X')@(p-pivot)
        v.co.x-=.14*t*max(0,(4.78-z)/.8)
weight(body,torso)
head=load('head');position(head,(0,-.367,6.625),2.53,-5,'X');weight(head,'head')
grip=Vector((-1.69,-.55,3.68))
sword=load('sword');position(sword,grip,4.08,31,'Y',(0,0,.378));weight(sword,'R_Wrist')
if (W/'parts/shield/calibrated.png').exists():
    shield=load('shield');position(shield,(1.49,-1.49,3.85),3.42,12,'Z');weight(shield,'L_Wrist')
if (W/'parts/hands/calibrated.png').exists():
    from gauntlets import gloves
    gloves(load,weight,pieces,grip)
for o in pieces:print('PART',o.name,len(o.data.polygons),flush=True)
if stage:
    camera()
    for view,a in angles.items():render(stage,(0,0,3.75),8.25,view,a,'clay',896)
    for name,p,s in [('head',(0,-.2,6.45),3.3),('chest',(0,0,5.35),3.6),('sword',(-2.3,-.5,2.32),4.55),('grip',grip,1.75)]:
        render(stage,p,s,name,0,'clay',512)
    sys.exit(0)
select(body)
for o in pieces:o.select_set(True)
bpy.ops.object.join();body.name='Warlord'
mod=body.modifiers.new('Provisional','ARMATURE');mod.object=arm
arm.animation_data_create();act=bpy.data.actions.new('neutral');arm.animation_data.action=act
for f in [1,18]:arm.pose.bones['root'].keyframe_insert(data_path='location',frame=f)
bpy.ops.wm.save_as_mainfile(filepath=str(W/'master.blend'))
camera()
for mode in ['colour','clay']:
 for view,a in angles.items():
    render('fit'+mode,(0,0,3.75),8.25,view,a,mode,896)
    render('fit'+mode,(0,-.2,6.45),3.3,'head'+view,a,mode,512)
 for name,p,s in [('grip',grip,1.75),('arm',(1.47,-.99,4.15),2.3),('chest',(0,0,5.35),3.6),('sword',(-2.3,-.5,2.32),4.55)]:
    render('fit'+mode,p,s,name,0 if name!='arm' else 150,mode,512)
