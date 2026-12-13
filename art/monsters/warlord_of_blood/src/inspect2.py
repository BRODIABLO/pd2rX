from pathlib import Path
from PIL import Image
p=Path('review/2');d=Path('inspect2');d.mkdir(exist_ok=True)
for path in p.glob('*.png'):
 im=Image.open(path);w,h=im.size
 for j in range(0,h,1300):
    for i in range(0,w,1800):
        im.crop((i,j,min(i+1800,w),min(j+1300,h))).save(d/(path.stem+str(j//1300)+str(i//1800)+'.png'))
