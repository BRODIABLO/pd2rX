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
