from assetkit.monster3d import author
import subprocess
author.SHEET_TILE=320
run=subprocess.run
def render(args,*a,**kw):
 if 'assetkit.view' in args:args.extend(['--size','520x520'])
 return run(args,*a,**kw)
subprocess.run=render
author.cmd_sheet(['stage','stage/data','review/4/hdleg.png'])
