import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
d=np.load('survey.npz');v,f,m=d['v'],d['f'],d['m']
def comps(mask):
 a,b,c=f[mask].T
 _,l=connected_components(coo_matrix((np.ones(len(a)*2),(np.r_[a,b],np.r_[b,c])),shape=(len(v),)*2),directed=False)
 return [v[l==i] for i in np.unique(l[a]) if (l==i).sum()>10]
for z in [3.6,3.2,2.8,2.4,1.8,1.3]:
 print(z,[(len(p),p.min(0).round(2).tolist(),p.max(0).round(2).tolist()) for p in comps((m==0)&(v[f,2].max(1)<z))])
s=v[np.unique(f[m==3])]-[1.49,-1.49,3.85]
x,y,z=s @ np.array([.978,.208,0]),s @ np.array([-.208,.978,0]),s[:,2]
for i in np.arange(-1,1.4,.2):
 q=y[(abs(z-i)<.1)&(abs(x)<.46)]
 print(round(i,2),np.percentile(q,[0,30,50,70,90,100]).round(3))
for i in range(5):
 p=v[np.unique(f[m==i])]
 print(i,p.min(0),p.max(0))
