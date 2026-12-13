# Legacy colour prep: the D2 palette has only four violets, all far more saturated than the robe, so a plain
# nearest-colour quantise turns the violet robe blue-grey. Boost saturation on violet hues (lightness kept) in the
# rendered frames before `author legacy`. py -3 legacy_violet.py <render dir> <out dir> [gain]
import shutil
import sys
from pathlib import Path

import numpy as np
from PIL import Image
from skimage.color import hsv2rgb, rgb2hsv

src, dst = Path(sys.argv[1]), Path(sys.argv[2])
gain = float(sys.argv[3]) if len(sys.argv) > 3 else 3.0
LO, HI = 250 / 360, 340 / 360  # violet hue band


def boost(rgba: np.ndarray) -> np.ndarray:
    hsv = rgb2hsv(rgba[..., :3])
    h = hsv[..., 0]
    w = np.clip(np.minimum(h - LO, HI - h) / (15 / 360), 0, 1)  # 1 inside the band, fading out over 15 degrees
    hsv[..., 1] = np.clip(hsv[..., 1] * (1 + (gain - 1) * w), 0, 1)
    out = rgba.copy()
    out[..., :3] = hsv2rgb(hsv)
    return out


assert boost(np.array([[[0.5, 0.5, 0.5, 1.0]]]))[0, 0, :3].tolist() == [0.5, 0.5, 0.5]  # greys untouched
for p in src.rglob("*.png"):
    q = dst / p.relative_to(src)
    q.parent.mkdir(parents=True, exist_ok=True)
    a = np.asarray(Image.open(p).convert("RGBA")).astype(float) / 255
    Image.fromarray((boost(a) * 255 + 0.5).astype(np.uint8)).save(q)
shutil.copy(src / "render.json", dst / "render.json")
print("violet boost x%.1f: %s -> %s" % (gain, src, dst))
