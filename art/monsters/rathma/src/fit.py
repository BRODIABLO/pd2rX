import bpy,bmesh,math,sys,numpy as np
from mathutils import Vector
from pathlib import Path
W=Path(__file__).resolve().parents[1];sc=bpy.context.scene;rig=bpy.data.objects['rig'];col=bpy.data.collections['LOD0']
bpy.context.view_layer.objects.active=rig;bpy.ops.object.mode_set(mode='EDIT');bones=rig.data.edit_bones
def fit(n,p,t):
 b=bones[n];b.head=p;b.tail=t
fit('chest',(0,-.21,8.32),(0,-.28,10.04));fit('neck_01',(0,-.28,10.04),(0,-.34,10.48));fit('neck_02',(0,-.34,10.48),(0,-.38,10.99));fit('head',(0,-.38,10.99),(0,-.45,11.78))
for side,s in [('R_',-1),('L_',1)]:
 shoulder=(.88*s,-.33,9.91);elbow=(1.61*s,-.24,8.66);wrist=(2.30*s,-.30,7.72)
 fit(side+'Clavicle',(.17*s,-.27,10),shoulder);fit(side+'UpperArm',shoulder,elbow);fit(side+'ForeArm',elbow,wrist);fit(side+'Wrist',wrist,(2.81*s,-.39,7.15))
 fit(side+'spike_01',(.55*s,.34,10.24),(1.17*s,1,11.75));fit(side+'spike_02',(1.40*s,1.22,14.55 if s<0 else 12.13),(1.43*s,1.24,14.98 if s<0 else 12.45))
bpy.ops.object.mode_set(mode='OBJECT')
def sat(v):return min(1,max(0,v))
def bind(o,n):
 o.parent=rig;o.modifiers.new('Skin','ARMATURE').object=rig
 o.vertex_groups.clear()
 groups={b.name:o.vertex_groups.new(name=b.name) for b in rig.data.bones}
 for v in o.data.vertices:
  x,y,z=v.co;r=abs(x);s='L_' if x>0 else 'R_'
  if n=='cathedral':weights={'chest':1}
  elif n=='locks':weights={'head':sat((z-9.7)/1.16),'chest':1-sat((z-9.7)/1.16)}
  elif n=='gold':weights={'spine_01':1}
  elif z>6.25 and r>max(1.01,2.16-(z-7.3)*.53) and z<10.26:
   a=sat((z-8.39)/.49);w=sat((7.94-z)/.4);c=sat((z-9.43)/.65)
   weights={s+'UpperArm':a-c,s+'ForeArm':1-a-w,s+'Wrist':w,'chest':c}
  elif z>9.9:
   h=sat((z-10.45)/.63);l=sat((z-9.9)/.55)
   weights={'chest':1-l,'neck_01':l*(1-h),'head':h}
  elif z>7.45:
   t=sat((z-7.45)/1.18);weights={'chest':t,'spine_03':1-t}
  else:
   t=sat((z-6.96)/.49);weights={'spine_01':1-t,'spine_03':t}
  for k,w in weights.items():
   if w>0:groups[k].add([v.index],w,'REPLACE')
for n in ['figure','cathedral']:
 d=W/'parts'/n
 with bpy.data.libraries.load(str(d/('slender.blend' if n=='figure' else 'part.blend'))) as (a,b):b.objects=['low_'+n]
 o=b.objects[0];col.objects.link(o)
 if n=='figure':
  bm=bmesh.new();bm.from_mesh(o.data);seen=set()
  for v in list(bm.verts):
   if v in seen:continue
   q=[v];seen.add(v)
   for u in q:
    for e in u.link_edges:
     j=e.other_vert(u)
     if j not in seen:seen.add(j);q.append(j)
   if len(q)<1000 and max(t.co.z for t in q)<5.6:bmesh.ops.delete(bm,geom=q,context='VERTS')
  # Draw both frayed panels into the same suspended point.
  for v in bm.verts:
   x,y,z=v.co
   if z<4.2:
    t=sat((z-.55)/3.65)
    v.co.y=y*(.035+.965*t*t*(3-2*t))-.16*(1-t)
   if 10.22<z<10.93 and abs(x)<.39 and y<-.5:
    v.co.y+=.083*math.exp(-((z-10.59-.26*abs(x))/.16)**2)*sat((.39-abs(x))/.13)
   if abs(x)>2.12:
    t=(abs(x)-2.298)*.6402-(z-7.713)*.7682
    r=(abs(x)-2.298)*.7682+(z-7.713)*.6402
    thumb=sat((r-y-.64)/.14)*sat((.82-t)/.18)*sat((t-.12)/.42)
    v.co.y-=.055*thumb
    v.co.z+=.035*thumb
    if t>.85:
     v.co.y+=.045*sat((t-.85)/.26)*( -.305-.19*t-.45*r-y)
  bm.to_mesh(o.data);bm.free()
 mt=o.data.materials[0];nt=mt.node_tree
 for node in nt.nodes:
  if node.type!='TEX_IMAGE' or not node.image:continue
  key=Path(node.image.filepath).stem
  if key in ('albedo','orm','normal'):
   node.image=bpy.data.images.load(str(d/({'albedo':'calibrated','orm':'finish','normal':'detail'}[key]+'.png')))
   if key!='albedo':node.image.colorspace_settings.name='Non-Color'
   else:nt.nodes.active=node
 bind(o,n)
exec((W/'src/adorn.py').read_text())
rig.animation_data_create();rig.animation_data.action=bpy.data.actions.new('neutral')
for f in [1,17]:rig.pose.bones['chest'].keyframe_insert(data_path='location',frame=f)
rig.hide_render=True;sc.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(W/'master.blend'))
