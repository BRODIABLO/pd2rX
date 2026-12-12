from pathlib import Path
p=Path('src/partition.py')
s=p.read_text().replace(' cut=e[',''' if not front:
    _,inv=connected_components(coo_matrix((np.ones(len(a)),(a,c)),shape=(n,n)).tocsr()[~l][:,~l],directed=False)
    l[~l]=np.bincount(inv)[inv]<65
    for i in range(20):
        deg=np.bincount(e[ids[l[a]!=l[c],0]].flatten())
        if deg.max()<=2:break
        j=np.where(deg>2)[0][0]
        l[(q==j).any(1)]=True
 cut=e[''')
exec(s)
p=Path('src/refine2.py')
s=p.read_text().replace('2030,1611),(1259,79),(263,221','1825,275),(1075,925),(1725,1075')
s=s[:s.index('caps=')]+'''# Close every boundary independently, never reuse an interior diagonal.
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
'''+s[s.index('for v in list(bm.verts)'):]
s=s[:s.index(' if mat==3:')]+s[s.index(' if mat==4'):]
s=s.replace("L='L_Wrist';R='R_Wrist'","""L='L_Wrist';R='R_Wrist'
# Padded inner escutcheon covers the old attachment points.
rings=[]
for d,r in [(-.045,.83),(.096,1),(.122,.966),(.147,.88),(.168,.56),(.172,.11)]:
 rings.append([Vector((1.54,-1.48,3.94))+Vector((.978,.208,0))*(r*.604*math.cos(j*math.pi/16))+Vector((-.208,.978,0))*d+Vector((0,0,.987*r*math.sin(j*math.pi/16))) for j in range(32)])
sweep(rings,L,lambda i,j:1 if i==1 else 2)""")
s=s.replace('(-1.706,-.722,3.615)','(-1.706,-.744,3.601)').replace('(-1.754,-.709,3.611)','(-1.754,-.732,3.598)').replace('(-1.766,-.699,3.61)','(-1.766,-.721,3.597)').replace('-.14*p.dot','-.085*p.dot')
s=s.replace('bm.to_mesh(me)',"assert all(e.is_manifold for e in bm.edges)\nbm.to_mesh(me)")
s=s.replace("if n.type=='TEX_IMAGE' and n.name in ('Image Texture','orm'):","if n.type=='TEX_IMAGE' and n.name=='Image Texture.003' and m.name=='hands':n.image.filepath=str(W/'parts/hands/plate_normal.png');n.image.reload()\n    if n.type=='TEX_IMAGE' and n.name in ('Image Texture','orm'):")
Path('src/final2.py').write_text(s)
p=Path('src/paint2.py')
s=p.read_text().replace('range(5)','range(5)').replace('1.28+24','1.21+19').replace('1.44+13','1.32+11').replace('187+R*.43','137+R*.54').replace('.047-seam','.038-seam').replace('225+30*sat(1-eye)','168+72*sat(1-eye)').replace('/.043','/.033').replace('/.091','/.078').replace('t-.55','t-.645').replace('tint(mask,[1,.681,.425]','tint(mask*0,[1,.681,.425]').replace('1.08+21','1.06+16')
Path('src/finishpaint2.py').write_text(s)
