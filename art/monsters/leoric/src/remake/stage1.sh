#!/bin/sh
# Stage 1: generator high poly -> game meshes, UVs and bakes (stage1.blend, bake/*), AO, normal maps flipped to +z,
# and the object-space position bakes (bake/<set>_pos.npy) that cranium.py reads.
# Needs LEORIC_WORK (run folder: remake/ holds the generator outputs), BLENDER, Python with numpy, Pillow and OpenCV,
# and XATLAS_PYTHON (a Python with the xatlas package; default `python`).
set -e
H=$(cd "$(dirname "$0")" && pwd); S="${LEORIC_WORK:?}/remake"; B="${BLENDER:-blender}"; cd "$S"
BAKE_DEV=GPU "$B" -b --python-exit-code 1 -P "$H/build1_bl.py" -- "$S/stage1.blend" 28000 10500 300 0.010 0.007 > build1.log 2>&1
grep -a "LO " build1.log || true
"$B" -b --python-exit-code 1 -P "$H/aobake_bl.py" > aobake.log 2>&1
py -3 -c "
import numpy as np; from PIL import Image
for s in ['body','head']:
  a=np.asarray(Image.open('bake/%s_nrm.png'%s).convert('RGB')).astype(np.float32)/255*2-1
  inv=a[...,2]<0; a=np.where(inv[...,None],-a,a)
  Image.fromarray(((a+1)/2*255+0.5).clip(0,255).astype('uint8')).save('bake/%s_nrm.png'%s)"
"$B" -b --python-exit-code 1 -P "$H/posbake_bl.py" > posbake.log 2>&1
OPENCV_IO_ENABLE_OPENEXR=1 py -3 -c "
import cv2, numpy as np
for s in ['body','head']:
  a=cv2.imread('bake/%s_pos.exr'%s, cv2.IMREAD_UNCHANGED)[...,:3][...,::-1].astype(np.float32); np.save('bake/%s_pos.npy'%s,a)"
