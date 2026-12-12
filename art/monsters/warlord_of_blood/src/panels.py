import numpy as np
from PIL import Image
d=np.load('survey.npz');v,f,m,uv=d['v'],d['f'],d['m'],d['uv'].reshape(-1,3,2)
q=f[m==0];x,y,z=v[q].mean(1).T
u,w=(uv[m==0].mean(1)*2048).astype(int).T
r,g,b=np.array(Image.open('parts/front/albedo.png'))[::-1][w,u,:3].astype(float).T
red=(r>1.68*g)&(r>20)
for h in np.arange(2.2,3.95,.2):
 print(round(h,1))
 for j in np.arange(-.25,.86,.1):
    a=(abs(z-h)<.1)&(abs(y-j)<.05)&(x>0)
    print(''.join('R' if red[a&(abs(x-k)<.05)].mean()>.5 else '.' if (a&(abs(x-k)<.05)).any() else ' ' for k in np.arange(.05,1.55,.1)))
