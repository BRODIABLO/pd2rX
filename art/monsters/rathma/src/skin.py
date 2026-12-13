exec(open('src/components.py').read().split('for fn')[0])
from skimage.measure import marching_cubes
for n in sys.argv[1:]:
 a=np.load('high/'+n+'_closed.npz');v=a['v'];f=a['f']
 _,l=connected_components(coo_matrix((np.ones(f.size,'b'),(f.ravel(),np.roll(f,1,1).ravel())),shape=(len(v),len(v))),directed=False)
 keep=np.bincount(l)[l]>(6000 if n=='figure' else 2000)
 f=(keep.cumsum()-1)[f[keep[f[:,0]]]]
 v=v[keep]
 np.savez('high/'+n+'_skin.npz',v=v,f=f)
