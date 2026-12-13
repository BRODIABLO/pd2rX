import sys,bmesh,math
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from views import *
from mathutils import Matrix
body=bpy.data.objects['Warlord'];me=body.data
for m in me.materials:
 for n in m.node_tree.nodes:
    if n.type=='TEX_IMAGE' and n.name=='Image Texture.003' and m.name=='hands':n.image.filepath=str(W/'parts/hands/plate_normal.png');n.image.reload()
    if n.type=='TEX_IMAGE' and n.name in ('Image Texture','orm'):
        n.image.filepath=str(W/'parts'/m.name/('giltorm.png' if n.name=='orm' else 'gilt.png'));n.image.reload()
bm=bmesh.new();bm.from_mesh(me);bm.faces.ensure_lookup_table()
uv=bm.loops.layers.uv.active;wt=bm.verts.layers.deform.active
def group(name):return body.vertex_groups[name].index
def assign(v,name):
 v[wt].clear();v[wt][group(name)]=1
sw=[(1825,275),(1075,925),(1725,1075)]
def finish(face,k,mat=4):
 face.material_index=mat;u,y=sw[k]
 for j,l in enumerate(face.loops):
    a=math.tau*j/len(face.loops)
    l[uv].uv=((u+8*math.cos(a))/2048,1-(y+8*math.sin(a))/2048)
panel=np.load(str(W/'panels.npy'))
rear={bm.faces[i] for i in np.where(panel==2)[0]}
front={bm.faces[i] for i in np.where(panel==1)[0]}
edge=[e for e in bm.edges if sum(f in rear for f in e.link_faces)==1]
bmesh.ops.split_edges(bm,edges=edge)
for faces,s in [(rear,1),(front,-1)]:
 for v in {v for f in faces for v in f.verts}:
    x,y,z=v.co;t=min(1,max(0,(3.77-z)/.88))
    if s==1:
        v.co.y+=t*(.19+.08*abs(x));v.co.x+=t*.092*x
    else:v.co.y-=t*.056
    assign(v,'C_BackCloth_back_cloth1' if s==1 else 'C_FrontCloth_front_cloth1')
boundary=[e for e in bm.edges if e.is_boundary]
# Close every boundary independently, never reuse an interior diagonal.
pending=set(boundary)
while pending:
 e=pending.pop();ring=list(e.verts)
 while ring[-1]!=ring[0]:
    e=next(e for e in ring[-1].link_edges if e in pending)
    pending.remove(e);ring.append(e.other_vert(ring[-1]))
 ring.pop()
 while len(ring)>3:
    choices=[]
    for i,v in enumerate(ring):
        a,b=ring[i-1],ring[(i+1)%len(ring)]
        if not bm.edges.get((a,b)):
            choices.append(((a.co-b.co).length,i))
    if not choices:
        c=bm.verts.new(sum((v.co for v in ring),Vector())/len(ring))
        c.copy_from(ring[0]);c.co=sum((v.co for v in ring),Vector())/len(ring)
        for j,v in enumerate(ring):finish(bm.faces.new((ring[j-1],v,c)),0)
        break
    _,i=min(choices)
    finish(bm.faces.new((ring[i-1],ring[i],ring[(i+1)%len(ring)])),0)
    ring.pop(i)
 if len(ring)==3:finish(bm.faces.new(ring),0)
print('CAPS',len(boundary),sum(not e.is_manifold for e in bm.edges),flush=True)
for v in list(bm.verts):
 mat=v.link_faces[0].material_index;x,y,z=v.co
 if mat==4 and x<0:
    p=v.co-Vector((-1.69,-.55,3.68));axis=Vector((-.515,0,-.857))
    if y<-.554:
        v.co+=axis*(-.085*p.dot(axis)*min(1,(-.554-y)*18))
        v.co.y-=.014
# closed section sweeps, trim along the edges
def sweep(rings,bone,colors,loop=False):
 rows=[]
 for ring in rings:
    rows.append([bm.verts.new(p) for p in ring])
    for v in rows[-1]:assign(v,bone)
 for i in range(len(rows) if loop else len(rows)-1):
    a,b=rows[i],rows[(i+1)%len(rows)]
    for j in range(len(a)):
        f=bm.faces.new((a[j-1],a[j],b[j],b[j-1]));finish(f,colors(i,j));f.smooth=True
 if not loop:
    for row in (rows[0],rows[-1]):finish(bm.faces.new(row),0)
def tube(points,rs,bone,colors,ref=(1,0,0)):
 p=list(map(Vector,points));rings=[]
 for i,c in enumerate(p):
    axis=(p[min(i+1,len(p)-1)]-p[max(i-1,0)]).normalized()
    b=axis.cross(Vector(ref)).normalized();a=b.cross(axis)
    rings.append([c+rs[i]*(math.cos(j*math.pi/6)*a+math.sin(j*math.pi/6)*b) for j in range(12)])
 sweep(rings,bone,colors)
L='L_Wrist';R='R_Wrist'
# Padded inner escutcheon covers the old attachment points.
rings=[]
for d,r in [(.079,.83),(.122,1),(.139,.966),(.154,.88),(.168,.56),(.172,.11)]:
 rings.append([Vector((1.54,-1.48,3.94))+Vector((.978,.208,0))*(r*.604*math.cos(j*math.pi/16))+Vector((-.208,.978,0))*d+Vector((0,0,.987*r*math.sin(j*math.pi/16))) for j in range(32)])
sweep(rings,L,lambda i,j:1 if i==1 else 2)
tube([(1.64,-1.56,3.78),(1.64,-1.30,3.78),(1.61,-1.218,3.86),(1.61,-1.218,4.32),(1.61,-1.30,4.39),(1.61,-1.55,4.39)],[.082,.072,.06,.06,.072,.082],L,lambda i,j:2 if i==2 else 1)
# closed cuff and two shield anchors
c=Vector((1.48,-.821,4.367));axis=Vector((-.24,.82,.52)).normalized()
b=axis.cross(Vector((1,0,0))).normalized();a=b.cross(axis)
rings=[]
for i in range(32):
 t=i*math.pi/16
 rings.append([c+r*(math.cos(t)*a+math.sin(t)*b)+h*axis for r,h in [(.167,-.082),(.216,-.082),(.225,-.065),(.225,.065),(.216,.082),(.167,.082)]])
sweep(rings,L,lambda i,j:1 if j in (2,4) else 2,True)
for s in [-1,1]:
 tube([(1.48+s*.194,-.823,4.353),(1.49+s*.22,-.98,4.409),(1.5+s*.22,-1.56,4.52)],[.053,.046,.064],L,lambda i,j:2)
# overlapping thumb lames, metacarpal to index
tube([(-1.55,-.502,3.721),(-1.554,-.613,3.684),(-1.58,-.686,3.635),(-1.618,-.709,3.62),(-1.632,-.714,3.62),(-1.706,-.744,3.601),(-1.754,-.732,3.598),(-1.766,-.721,3.597)],[.073,.083,.077,.079,.069,.065,.046,.019],R,lambda i,j:1 if i in (3,6) or j==2 else 0,(0,0,1))
# finger plate infill
axis=Vector((-.515,0,-.857));across=Vector((-.857,0,.515));p=Vector((-1.69,-.55,3.68))
for t in [-.108,-.035,.038,.111]:
 tube([p+axis*t+across*h+Vector((0,y,0)) for h,y in [(-.124,-.038),(-.095,-.093),(-.048,-.119),(.059,-.119),(.104,-.081),(.124,-.03)]],[.034,.04,.042,.043,.039,.031],R,lambda i,j:1 if i==1 else 0,tuple(axis))
bmesh.ops.triangulate(bm,faces=[f for f in bm.faces if len(f.verts)>3])
bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
print('OPEN',sum(not e.is_manifold for e in bm.edges),flush=True)
assert all(e.is_manifold for e in bm.edges)
bm.to_mesh(me);me.update();bm.free()
bpy.ops.wm.save_as_mainfile(filepath=str(W/'master.blend'))
grip=Vector((-1.69,-.55,3.68))

camera()
for mode in ['colour','clay']:
 for view,a in angles.items():
    render('fit'+mode,(0,0,3.75),8.25,view,a,mode,896)
    render('fit'+mode,(0,-.2,6.45),3.3,'head'+view,a,mode,512)
 for name,p,s in [('grip',grip,1.75),('arm',(1.47,-.99,4.15),2.3),('chest',(0,0,5.35),3.6),('sword',(-2.3,-.5,2.32),4.55)]:
    render('fit'+mode,p,s,name,0 if name!='arm' else 150,mode,512)
