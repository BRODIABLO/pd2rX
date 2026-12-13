import numpy as np
def frame(v):
 x,y,z=v.T
 t=(abs(x)-2.298)*.6402-(z-7.713)*.7682
 r=(abs(x)-2.298)*.7682+(z-7.713)*.6402
 return t,r,y+.305
if __name__=='__main__':
 v=np.load('high/figure_skin.npz')['v'];t,r,d=frame(v)
 for a in np.arange(-.1,1.27,.05):
  m=(abs(t-a)<.012)&(abs(r)<.7)&(v[:,0]<-2.02)
  p=np.c_[r[m],d[m]];p=p[p[:,0].argsort()]
  print('%5.2f'%a,' '.join(str(np.rint(np.r_[q.min(0),q.max(0)]*100).astype(int)) for q in np.split(p,np.where(np.diff(p[:,0])>.028)[0]+1) if len(q)))
