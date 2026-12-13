"""RGBA generator inputs from the approved concept (copies only; concept/ untouched).
Own mask instead of gen.crop.crop_rgba: that fills every hole, which would close the open lancet arches."""
import sys, numpy as np
from pathlib import Path
from PIL import Image, ImageFilter
from scipy import ndimage
W = Path(__file__).resolve().parents[1]
# name: (source, box, thr, largest hole kept filled in px)
JOBS = {
    'front':      ('front', (0, 0, 1024, 1024), 22, 60),
    'head':       ('head', (0, 0, 1024, 1024), 14, 10**9),
    'spine':      ('spine', (0, 0, 1024, 1024), 20, 40),
    'hand_palm':  ('hands', (110, 0, 470, 1024), 20, 200),
    'hand_back':  ('hands', (560, 0, 920, 1024), 20, 200),
}
KEEP_OUT = {'front': [(470, 224, 552, 330), (0, 330, 1024, 1024)]}
def mask(c, bg, thr, hole_max, keep_out=()):
    d = np.linalg.norm(c - bg, axis=2)
    m = ndimage.binary_opening(d > thr, iterations=1)
    lab, n = ndimage.label(m)
    sizes = ndimage.sum(m, lab, range(1, n + 1))
    m = np.isin(lab, 1 + np.where(sizes >= max(300, sizes.max() * .002))[0])
    holes, k = ndimage.label(ndimage.binary_fill_holes(m) & ~m)
    hs = ndimage.sum(holes > 0, holes, range(1, k + 1))
    fill = hs <= hole_max
    if keep_out:  # holes centred in these boxes (head, chest) are mask misses, never real openings
        cy = ndimage.center_of_mass(holes > 0, holes, range(1, k + 1))
        fill |= np.array([any(x0 <= x <= x1 and y0 <= y <= y1 for x0, y0, x1, y1 in keep_out) for y, x in cy], bool)
    m |= np.isin(holes, 1 + np.where(fill)[0])
    return m
for name, (src, box, thr, hole_max) in JOBS.items():
    if len(sys.argv) > 1 and name not in sys.argv[1:]: continue
    im = np.asarray(Image.open(W / 'concept' / (src + '.png')).convert('RGB')).astype(float)
    bg = np.median(np.concatenate([im[:12, :12].reshape(-1, 3), im[:12, -12:].reshape(-1, 3), im[-12:, :12].reshape(-1, 3), im[-12:, -12:].reshape(-1, 3)]), 0)
    x0, y0, x1, y1 = box
    c = im[y0:y1, x0:x1]
    m = mask(c, bg, thr, hole_max, KEEP_OUT.get(name, ()))
    a = Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(.8))
    o = Image.fromarray(c.astype(np.uint8)).convert('RGBA'); o.putalpha(a)
    bb = o.getbbox(); o = o.crop(bb)
    s = int(max(o.size) * 1.08); canvas = Image.new('RGBA', (s, s)); canvas.paste(o, ((s - o.size[0]) // 2, (s - o.size[1]) // 2))
    canvas.save(W / 'input' / (name + '.png'))
    prev = Image.new('RGBA', canvas.size, (20, 30, 70, 255)); prev.alpha_composite(canvas)
    prev.convert('RGB').save(W / 'input' / (name + '_check.jpg'), quality=90)
    print(name, canvas.size, 'cover %.3f' % m.mean())
