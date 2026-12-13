from math import sin,cos,pi
verts=[];faces=[];uv=[]
def sweep(path,start,end,N=7):
 off=len(verts);L=len(path)
 for i,(x,y,z,r,th) in enumerate(path):
  for j in range(N):
   a=2*pi*j/N
   verts.append((x+r*cos(a),y+th*sin(a),z))
   if i:
    k=off+i*N+j;q=off+i*N+(j+1)%N
    faces.append((k-N,q-N,q,k) if path[0][2]<path[-1][2] else (k,q,q-N,k-N))
    u=start+(end-start)*j/N;v=start+(end-start)*(j+1)/N
    v0=.02+.96*(i-1)/(L-1);v1=.02+.96*i/(L-1)
    uv.extend([(u,v0),(v,v0),(v,v1),(u,v1)])
 for i in [0,L-1]:
  f=tuple(off+i*N+j for j in range(N))
  faces.append(f);uv.extend([((start+end)/2,.5)]*N)
for s in [-1,1]:
 for j in range(11):
  path=[];phase=j*1.82+s*.49
  for t in np.linspace(0,1,18):
   z=11.56-(1.96+.35*sin(phase)+.15*(j%3))*t
   x=s*(.322+.245*t+.023*(j-5)+(.042+.043*t)*sin(11*t+s*.7+.49*j)+.03*sin(17*t+phase))
   y=-.39-.67*t-.19*t**3-.08*sin(7*t+phase)+.042*(j%3)
   rad=(.049+.012*cos(phase))*min(1,.3+t*5,max(.025,(1-t)*2.65))
   path.append((x,y,z,rad,rad*.72))
  sweep(path,.02,.59,6)
 for j in range(6):
  phase=1.45*j+s*.4
  path=[]
  for t in np.linspace(0,1,14):
   z=11.49-(1.73+.23*sin(phase))*t
   x=s*(.19+.39*t+.070*sin(9*t+phase))
   y=-.30+.088*j+.037*sin(8*t+phase)-.19*t*t-.33*sat((t-.32)/.43)
   rad=.061*min(1,.3+t*4,max(.025,(1-t)*3))
   path.append((x,y,z,rad,rad))
  sweep(path,.03,.58,6)
def object_for(n):
 me=bpy.data.meshes.new(n);me.from_pydata(verts,[],faces);me.update()
 me.uv_layers.new().data.foreach_set('uv',np.float32(uv).ravel())
 bm=bmesh.new();bm.from_mesh(me);bmesh.ops.recalc_face_normals(bm,faces=bm.faces[:])
 for f in bm.faces:f.smooth=True
 bm.to_mesh(me);bm.free();o=bpy.data.objects.new(n,me);col.objects.link(o);me.materials.append(accent);bind(o,n)
 verts.clear();faces.clear();uv.clear()
accent=bpy.data.materials.new('rathma_accents');accent.use_nodes=True;nt=accent.node_tree
for k in ['orm','albedo']:
 t=nt.nodes.new('ShaderNodeTexImage');t.name=k;t.image=bpy.data.images.load(str(W/'parts'/('accents_'+k+'.png')))
 if k=='albedo':nt.links.new(t.outputs[0],nt.nodes['Principled BSDF'].inputs['Base Color']);nt.nodes.active=t
 else:t.image.colorspace_settings.name='Non-Color'
object_for('locks')
sweep([(-.014,-.16*(1-t),.79+3.18*t,.027+.64*t,.055+.89*t**1.4) for t in np.linspace(0,1,22)],.596,.623,20)
object_for('lining')
for s in [-1,0,1]:
 path=[]
 for i in range(17):
  t=i/16;rad=.025+.012*(i%2)
  path.append((s*(.26-.06*t),-1.105+.47*t*t,6.81+1.06*t,rad,rad))
 sweep(path,.65,.98)
for z,r in [(5.83,.011),(5.91,.063),(5.95,.099),(6,.103),(6.035,.079),(6.09,.083),(6.12,.093),(6.55,.094),(6.58,.11),(6.62,.106),(6.65,.081),(6.71,.061),(6.74,.071),(6.78,.045),(6.92,.027)]:
 if z==5.83:path=[]
 path.append((0,-1.127,z-.22*(6.92-z),r*1.34,r*1.34))
sweep(path,.63,.985,12)
for j in range(6):
 a=j*pi/3;sweep([(.125*cos(a),-1.127+.125*sin(a),z,.016,.016) for z in [5.91,6.515]],.69,.92,5)
object_for('gold')
