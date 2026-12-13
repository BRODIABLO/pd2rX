import numpy as np,sys
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
for fn in sys.argv[1:]:
 a=np.load(fn);v=a['v'];f=a['f']
 n,l=connected_components(coo_matrix((np.ones(f.size,'b'),(f.ravel(),np.roll(f,1,1).ravel())),shape=(len(v),len(v))),directed=False)
 print(fn,n)
 for i in np.argsort(-np.bincount(l))[:8]:
  w=v[l==i];print(len(w),w.min(0),w.max(0))
