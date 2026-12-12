exec(open('src/panels.py').read().split('for h in')[0])
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import maximum_flow,breadth_first_order,connected_components
e=np.sort(np.stack((q,np.roll(q,1,axis=1)),2).reshape(-1,2),1)
ids=np.lexsort(e.T).reshape(-1,2)
assert (e[ids[:,0]]==e[ids[:,1]]).all()
a,c=ids.T//3;n=len(q)
length=np.linalg.norm(np.diff(v[e[ids[:,0]]],axis=1)[:,0],axis=1)
def split(front):
 low=(v[q,2].max(1)<2.42)
 mask=low[a]&low[c]
 _,labels=connected_components(coo_matrix((np.ones(mask.sum()),(a[mask],c[mask])),shape=(n,n)),directed=False)
 seed=np.zeros(n,bool)
 for l in np.unique(labels[low]):
    j=labels==l
    if z[j].min()>.5 and (y[j].mean()<-.5)==front:seed|=j
 area=(z<3.74)&((y<-.54)&(abs(x)<.69) if front else (y>-.36))
 cost=1+(length*170*(1+3*(red[a]==red[c]))).astype(int)
 g=coo_matrix((np.r_[cost,cost,np.where(seed,100000,np.where(area&red,24,0)),np.where(~area|(low&~seed),100000,np.where(red,0,17))],(np.r_[a,c,np.full(n,n),np.arange(n)],np.r_[c,a,np.arange(n),np.full(n,n+1)])),shape=(n+2,n+2)).tocsr()
 flow=maximum_flow(g,n,n+1).flow
 l=np.zeros(n+2,bool);l[breadth_first_order(g-flow,n,return_predecessors=False)]=1
 l=l[:n]
 _,ids2=connected_components(coo_matrix((np.ones(len(a)),(a,c)),shape=(n,n)).tocsr()[l][:,l],directed=False)
 l[l]=np.bincount(ids2)[ids2]>80
 cut=e[ids[l[a]!=l[c],0]]
 print(front,l.sum(),len(cut),np.unique(np.bincount(cut.flatten()),return_counts=True),v[cut].min((0,1)),v[cut].max((0,1)))
 return l
np.save('panels.npy',split(True).astype(int)+2*split(False))
