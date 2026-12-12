from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).parent))
from views import *
o=bpy.data.collections['LOD0'].objects[0];tex(o);camera()
n=o.name[4:]
for mode in ['clay','colour']:
 for name,a in angles.items():render(n+'low'+mode,(0,0,0),7.992,name,a,mode,768 if n=='front' else 512)
