from PIL import Image
from pathlib import Path
import sys
d=Path('parts')/sys.argv[1]
maps=[p for p in ['albedo','roughness','metal','normal','orm','calibrated'] if (d/(p+'.png')).exists()]
sheet=Image.new('RGB',(1536,512*((len(maps)+2)//3)))
for i,k in enumerate(maps):
 im=Image.open(d/(k+'.png'));sheet.paste(im.resize((512,512)),(i%3*512,i//3*512))
sheet.save(d/'maps.png')
