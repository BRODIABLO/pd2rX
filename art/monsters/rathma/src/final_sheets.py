from pathlib import Path
from PIL import Image,ImageFont,ImageDraw,ImageOps
import numpy as np,json,hashlib,shutil
from scipy import ndimage as nd
r=Path(__file__).resolve().parents[1]; c=r/'concept'
f=c/'front.png';h=c/'hero_vfx.png';g=r/'directions_r3/optA_refined/gameplay_iso.png';m=r/'src/native640/mephisto_k0.png'
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def new(w,y,title):
 global sheet,d
 sheet=Image.new('RGB',(w,y),'#12151a');d=ImageDraw.Draw(sheet);label(44,32,'R A T H M A      /      '+title,29,'#e3d3b5')
 d.line((44,90,w-44,90),'#665e51',2)
def label(x,y,t,z=23,col='#dee2e6'):
 d.text((x,y),t,font=ImageFont.truetype('segoeui.ttf',z),fill=col)
def save(n,p,refs):
 a=c/(n+'.png');sheet.save(a);a.with_suffix('.png.json').write_text(json.dumps(dict(prompt=p,refs=[str(x) for x in refs],source_sha256=[sha(x) for x in refs],generator='src/final_sheets.py',sha256=sha(a)),indent=2))
front=Image.open(f).convert('RGB');hero=Image.open(h).convert('RGB')
new(1510,1040,'01     PHYSICAL FORM   +   SPECTRAL FIRE')
for x,a,t in [(44,front,'01    Physical model'),(765,hero,'02    Separate aura')]:
 sheet.paste(a.resize((700,700),Image.Resampling.LANCZOS),(x,116));label(x,835,t,31,'#8edaff')
for x,lines in [(44,['Bone arches grow from the shoulder blades.','Keep ribs, eyes, belt and all three pendants distinct.','Bake neutral surfaces without blue spill.']),(765,['Layer rising fire behind the head and across both shoulders.','Blue tongues follow each pinnacle. Cyan gathers in the palms.','Fade during collapse. Leave the ground and cast cues clear.'])]:
 for i,t in enumerate(lines):label(x,894+38*i,t,23)
save('vfx_ref','Pair approved clean model and lit hero with attachment and surface notes.',[f,h])
new(1440,1130,'02     SURFACE STUDIES   /   sRGB TARGETS')
for i,(a,b,title,desc,colors) in enumerate([
(front,(466,332,566,432),'Bone ivory','Dry ridges, darker pores and recessed sutures.',['62534a','a89483','d8c9ba']),
(front,(454,680,554,780),'Charcoal brocade','Matte woven folds with fine wear along the scallops.',['242120','494441','736c64']),
(front,(454,475,554,575),'Oxidized silver   /   aged gold','Tarnished links and warm thread on raised edges.',['52443a','928679','c5a882']),
(hero,(351,168,451,268),'Spectral blue   /   cold cyan','Separate light and fire. Preserve a dark gap around the face.',['0923a9','006aff','74edff'])]):
 y=120+249*i;sheet.paste(a.crop(b).resize((220,220),Image.Resampling.LANCZOS),(44,y));label(310,y,title,33,'#e3d3b5');label(310,y+55,desc,24)
 for j,col in enumerate(colors):
  x=310+j*352;d.rectangle((x,y+114,x+326,y+174),'#'+col);label(x,y+180,'#'+col.upper(),20)
save('materials','Approved detail crops and art-directed sRGB swatches for four material families.',[f,h])
def at(a,H):return a.resize((round(a.width*H/a.height),H),Image.Resampling.LANCZOS)
def put(a,x,y,k=1):
 a=a.resize((a.width*k,a.height*k),Image.Resampling.NEAREST);sheet.paste(a,(x-a.width//2,y),a if a.mode=='RGBA' else None)
native=Image.open(m);native=native.crop(native.getbbox())
arr=np.asarray(front).astype(int);mask=(arr.max(2)-arr.min(2)>5)|(arr.mean(2)<184)
mask=nd.binary_closing(mask,iterations=2);mask=nd.binary_opening(mask)
cut=front.convert('RGBA');cut.putalpha(Image.fromarray(mask.astype('uint8')*255));cut=cut.crop(cut.getbbox())
iso=Image.open(g).convert('RGB').crop((378,252,636,700))
sil=Image.new('RGB',iso.size,'#1b1b1e');ar=np.asarray(iso).astype(int);mask=(ar.max(2)-ar.min(2)>12)|(ar.mean(2)>42)
sil.paste('#d2c8b6',(0,0,*iso.size),Image.fromarray(nd.binary_fill_holes(nd.binary_closing(mask,iterations=3)).astype('uint8')*255))
new(1910,1340,'03     SILHOUETTE   /   SCALE CHECK')
d.rectangle((40,160,1868,1296),'#1b1b1e')
label(48,105,'NU    /    Mephisto and clean front     251 px at 1x',26);label(1190,105,'Isometric    /    112 px target',26)
for a,x in [(at(native,251),242),(at(cut,251),514)]:put(a,x,182)
bbox=sil.convert("L").point(lambda p:255 if p>100 else 0).getbbox();iso=iso.crop(bbox);sil=sil.crop(bbox)
for a,x in [(iso,1370),(sil,1660)]:
 put(at(a,112),x,240);put(at(a,112),x,610,4)
label(1500,270,'1x',28);label(1500,495,'4x',28);label(48,464,'3x    /    nearest neighbour',24,'#8edaff')
put(at(native,251),422,520,3);put(at(cut,251),916,520,3)
label(1190,1120,'Dark stone    /    fire envelope',25,'#8edaff');label(1190,1175,'Concept projection only. Confirm apparent',22);label(1190,1209,'height and cast visibility in both renderers.',22)
save('readability','Native NU measured at 1x against clean front at 1x and 3x. Gameplay crop and silhouette on dark ground at 1x and 4x nearest.',[f,g,m])
if (c/'pose_cast.png.json').exists():
 for ext in ('.png','.png.json'):shutil.copyfile(c/('pose_cast'+ext),c/('pose_s2'+ext))
