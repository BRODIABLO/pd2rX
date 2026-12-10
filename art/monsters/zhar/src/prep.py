# Generator inputs: concept front with the staff masked out (hem behind the ferrule inpainted), head and staff crops.
# Zhar only (mask boxes by hand from gridded zooms); adapted from examples/monster_author/leoric/remake/prep.py.
import tempfile
import os, sys, numpy as np
from PIL import Image
from scipy import ndimage
W = os.environ["ZHAR_RUN"]
sys.path.insert(0, os.environ["PYTHONPATH"].split(";")[0])
from assetkit.monster3d.gen.crop import crop_rgba
src = np.asarray(Image.open(W + "concept/front.png").convert("RGB")).copy()
staff = np.zeros(src.shape[:2], bool)
staff[0:252, 250:340] = True; staff[0:128, 340:374] = True          # crystal cage and shaft above the fist
staff[310:1010, 292:322] = True                                       # shaft and ferrule below the fist
hem = staff.copy(); hem[:972] = False                                 # hem behind the ferrule: inpaint, not cut
for y in range(972, 1010):                                             # mirror the hem from the right of the ferrule
    src[y, 292:322] = src[y, 352:322:-1]
Image.fromarray(src).save(os.path.join(tempfile.gettempdir(), "zh_front_inp.png"))
crop_rgba(os.path.join(tempfile.gettempdir(), "zh_front_inp.png"), (0, 0, 1024, 1024), W + "image3d/body_full.png")
im = np.array(Image.open(W + "image3d/body_full.png"))
im[..., 3][staff & ~hem] = 0
bgc = np.median(np.asarray(Image.open(W + "concept/front.png").convert("RGB"))[:8, :8].reshape(-1, 3), 0)
m = (im[..., 3] > 0) & (np.linalg.norm(im[..., :3].astype(float) - bgc, axis=2) > 30)   # enclosed background pockets
m = ndimage.binary_fill_holes(ndimage.binary_opening(m, iterations=1))
lab, n = ndimage.label(m); keep = lab == np.argmax(ndimage.sum(m, lab, range(1, n + 1))) + 1
im[..., 3] = np.where(keep, im[..., 3], 0)
ys, xs = np.nonzero(im[..., 3]); pad = 20
c = im[max(0, ys.min() - pad):ys.max() + pad, max(0, xs.min() - pad):xs.max() + pad]
Image.fromarray(c).save(W + "image3d/body_rgba.png")
crop_rgba(W + "concept/head.png", (0, 0, 1024, 1024), W + "image3d/head_rgba.png")
crop_rgba(W + "concept/staff.png", (0, 0, 1024, 1024), W + "image3d/staff_rgba.png")
for nm in ("body", "head", "staff"):
    a = Image.open(W + "image3d/%s_rgba.png" % nm); bg = Image.new("RGBA", a.size, (255, 0, 255, 255))
    bg.alpha_composite(a); bg.convert("RGB").save(W + "image3d/%s_check.png" % nm); print(nm, a.size)
