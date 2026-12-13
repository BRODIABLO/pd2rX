import numpy as np
from pathlib import Path
from PIL import Image
from scipy import ndimage as nd
d=np.load('survey.npz');v,f,m,uv=d['v'],d['f'],d['m'],d['uv'].reshape(-1,3,2)
def raster(t,p):
 out=np.zeros((2048,2048,3),'f')
 for tri,pts in zip(t*2048-.5,p):
    a,b,c=tri
    i,j=np.ceil(tri.min(0)).astype(int);k,l=np.floor(tri.max(0)).astype(int)
    X=np.arange(i,k+1)-a[0];Y=np.arange(j,l+1)[:,None]-a[1]
    u,w=b-a;c1,c2=c-a;det=u*c2-w*c1
    A=(X*c2-Y*c1)/det;B=(Y*u-X*w)/det
    h,r=np.where((A>=0)&(B>=0)&(A+B<=1))
    out[j+h,i+r]=pts[0]+A[h,r,None]*(pts[1]-pts[0])+B[h,r,None]*(pts[2]-pts[0])
 return out[::-1]
def sat(x):return np.clip(x,0,1)
for i,name in enumerate(['front','head','sword','shield','hands']):
 path=Path('parts')/name
 pos=raster(uv[m==i],v[f[m==i]])
 valid=pos[:,:,2]!=0
 grid=nd.distance_transform_edt(~valid,return_distances=False,return_indices=True)
 X,Y,Z=pos[tuple(grid)].transpose(2,0,1)
 x=abs(X)
 rgb=np.array(Image.open(path/'albedo.png').convert('RGB'),dtype='f')
 R,G,B=rgb.transpose(2,0,1).copy()
 def blend(mask,col):
    a=np.asarray(mask,dtype='f')[:,:,None]
    rgb[:]=rgb*(1-a)+np.broadcast_to(col,rgb.shape)*a
 def tint(mask,c,val):blend(mask,val[:,:,None]*np.array(c,'f'))
 gold=sat((R-B-6)/20)*sat((G-B-1)/10)
 if i==0:
    cloth=sat((R-G*1.65-8)/18)*(Z<4.25)
    tint(cloth,[1,.137,.193],R*1.32+11)
    tint(gold*(1-cloth),[1,.78,.45],R*1.21+19)
    # fan seam follows the outer ridge
    fan=(X>1.2)&(Z>5.25)&(Z<6.25)&(abs(Y)<.1)
    tint(fan*(1-gold)*sat((B-69)/25),[1,.97,.96],65+.14*B)
    seam=abs(Z-(5.28-.75*(x-.334)**2))
    slit=sat((.038-seam)/.026)*sat((x-.115)*30)*sat((.51-x)*30)*(Y<-.36)
    tint(slit,[1,.142,.105],137+R*.54)
    belt=(abs(Z-4.44)+x*.83)
    tint(sat((.017-abs(belt-.126))*110)*(Y<-.5),[1,.77,.42],R*.72+126)
 if i==1:
    tint(gold,[1,.785,.466],R*1.10+15)
    nape=(Y>-.207)&(x<.285)&(Z<6.78)
    a=np.arctan2(X,Y+.21)
    ribs=abs(np.sin(6*a))
    h=Z-.125*ribs
    lines=np.minimum(abs(h-6.245),abs(h-6.345))
    tint(nape*(1-gold),[.93,.95,1],R*.65+14+17*ribs)
    tint(nape*np.maximum(sat((.015-lines)*160),sat((.15-ribs)*12)),[1,.78,.43],R*.38+126+14*np.cos(Z*43))
    eye=((x-.135)/.078)**2+((Z-6.397-.19*(x-.135))/.033)**2
    tint(sat((1.45-eye)*1.6)*(Y<-.493),[1,.13,.082],168+72*sat(1-eye))
 if i==2:
    t=-(X+1.69)*.515-(Z-3.68)*.857
    blade=sat((t-.645)*28)
    tint(blade,[.82,.923,1],(R*.59+G*.41)*1.06+16)
    tint((1-blade)*gold,[1,.767,.43],R*1.03)
 if i==3:
    depth=-.208*(X-1.49)+.978*(Y+1.49)
    mask=sat((depth+.045)*24)*sat((.73-abs(X-1.5))*6)*sat((1.25-abs(Z-3.85))*4)
    tint(mask*0,[1,.681,.425],85+.26*R+6*np.cos(54*X+3*np.sin(12*Z)))
 if i==4:tint(gold,[1,.775,.465],R*1.23+16)
 med=nd.median_filter(rgb,size=(3,3,1))
 if i in (1,2,4):blend((abs(rgb-med).max(2)>44),med)
 Image.fromarray(np.clip(rgb,0,255).astype('uint8')).save(path/'gilt.png')
 print(name,flush=True)
