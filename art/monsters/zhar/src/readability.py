# Readability sheet: concept front cut from its flat grey ground, scaled to the native's height x size, beside the native
# on the game's dark ground, at 1x and 3x nearest. General (doc recipe), candidate for an assetkit tool.
import sys, numpy as np
from PIL import Image
front, native, size, out = sys.argv[1], sys.argv[2], float(sys.argv[3]), sys.argv[4]
GROUND = (0x1b, 0x1b, 0x1e)
a = np.asarray(Image.open(front).convert("RGB")).astype(int)[8:-8, 8:-8]   # generated images can carry a thin edge border
bg = np.median(np.concatenate([a[:8, :8].reshape(-1, 3), a[:8, -8:].reshape(-1, 3)]), 0)
mask = np.abs(a - bg).sum(2) > 30
ys, xs = np.nonzero(mask)
cut = np.dstack([a, mask * 255]).astype(np.uint8)[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
n = Image.open(native).convert("RGBA")
nb = n.getbbox(); n = n.crop(nb)
h = round(n.height * size)
c = Image.fromarray(cut).resize((max(1, round(cut.shape[1] * h / cut.shape[0])), h), Image.LANCZOS)
pad = 16
W = pad * 3 + c.width + n.width; H = pad * 2 + max(h, n.height)
sheet = Image.new("RGBA", (W, H), GROUND + (255,))
sheet.alpha_composite(c, (pad, H - pad - c.height))
sheet.alpha_composite(n, (pad * 2 + c.width, H - pad - n.height))
big = sheet.resize((W * 3, H * 3), Image.NEAREST)
final = Image.new("RGB", (W + big.width + pad, big.height), GROUND)
final.paste(sheet.convert("RGB"), (0, big.height - H)); final.paste(big.convert("RGB"), (W + pad, 0))
final.save(out)
print(out, "height", h, "concept width", c.width, "native", n.size)
