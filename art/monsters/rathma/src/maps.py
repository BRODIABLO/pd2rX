from PIL import Image
from pathlib import Path
import sys
for n in sys.argv[1:]:
    d=Path('parts')/n
    maps=[p for p in ['albedo','roughness','metal','normal','orm','calibrated'] if (d/(p+'.png')).exists()]
    sheet=Image.new('RGB',(1536,512*((len(maps)+2)//3)))
    for i,k in enumerate(maps):
        sheet.paste(Image.open(d/(k+'.png')).convert('RGB').resize((512,512)),(i%3*512,i//3*512))
    sheet.save(d/'maps.png')
