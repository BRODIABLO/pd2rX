import numpy as np,sys
from scipy import ndimage as nd
from skimage.measure import marching_cubes
for n in sys.argv[1:]:
 a=np.load('high/'+n+'.npz');v=a['v'];f=a['f']
 pitch=.015 if n=='figure' else .014
 base=v.min(0)-pitch*6
 v=(v-base)/pitch
 grid=np.zeros(tuple(np.ceil(v.max(0)+7).astype(int)),bool)
 print(n,grid.shape,flush=True)
 def dot(p):grid[tuple(np.rint(p).astype(int).T)]=1
 dot(v)
 for i in range(0,len(f),100000):
  tri=v[f[i:i+100000]]
  for k in range(12):
   a,b,c=tri.transpose(1,0,2)
   dot((a+b+c)/3)
   m=(tri.max(1)-tri.min(1)).max(1)>1.45
   if not m.any():break
   a,b,c=a[m],b[m],c[m];d,e,g=(a+b)/2,(b+c)/2,(a+c)/2
   dot(d);dot(e);dot(g)
   tri=np.vstack([np.stack(t,1) for t in [(a,d,g),(b,d,e),(c,e,g),(d,e,g)]])
 ball=nd.generate_binary_structure(3,2)
 original=grid.copy();grid=nd.binary_dilation(grid,ball)
 if n=='figure':
  for i in range(grid.shape[2]):
   s=grid[:,:,i]
   if base[2]+pitch*i>8.6:s=nd.binary_closing(s,iterations=3)
   grid[:,:,i]=nd.binary_fill_holes(s)
  # join belt pendants to the robe at their chains
 if n=='figure':
  for i in range(grid.shape[0]):
   if abs(base[0]+i*pitch)>2.42:
    grid[i]=nd.binary_fill_holes(original[i])
 grid=nd.binary_fill_holes(grid)
 lab,count=nd.label(grid);sizes=np.bincount(lab.ravel());sizes[0]=0
 print('islands',sorted(sizes,reverse=True)[:15],flush=True)
 grid=sizes[lab]> (1100 if n=='figure' else 500)
 del lab
 field=nd.gaussian_filter(grid.astype('f'),1.05 if n=='figure' else .82)
 if n=='figure':
  # smooth deltoid, forearm junctures
  x,y,z=np.ogrid[tuple(slice(0,l) for l in grid.shape)]
  r=np.abs((x*pitch+base[0])/14.545);h=(z*pitch+base[2]-.6)/14.545-.493
  w=np.clip((.021-abs((r-.158)*.64-(h+.004)*.768+.043))/.014,0,1)*(r>.094)
  lo=int((6.9-base[2])/pitch);hi=int((8.9-base[2])/pitch)
  q=field[:,:,lo:hi];q+=w[:,:,lo:hi]*(nd.gaussian_filter(q,2.5)-q)
 if n=='figure':
  for j in [slice(0,65),slice(-65,None)]:
   field[j]=nd.gaussian_filter(grid[j].astype('f'),.70)+.15
 p,f,_,_=marching_cubes(field,.60,allow_degenerate=False)
 np.savez('high/'+n+'_closed.npz',v=p*pitch+base,f=f[:,::-1])
