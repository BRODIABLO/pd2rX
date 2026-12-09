"""Draw joints.json bones over the preview_bl front/side renders (ortho 11.2 over 800 px, centre z 4.9; side cam y 1.0)."""
import sys, json
from PIL import Image, ImageDraw
J = json.load(open(sys.argv[1])); pre = sys.argv[2]; k = 800 / 11.2
def P(view, p):
    x, y, z = p
    return (350 + x * k, 400 - (z - 4.9) * k) if view == "front" else (350 + (y - 1.0) * k, 400 - (z - 4.9) * k)
ims = []
for view in ("front", "side"):
    im = Image.open("%s_%s.png" % (pre, view)).convert("RGB"); d = ImageDraw.Draw(im)
    for n, (h, t) in J.items():
        c = (255, 80, 80) if n.startswith("L_") or "R_" not in n[:2] else (80, 255, 80)
        d.line([P(view, h), P(view, t)], fill=c, width=2)
        a = P(view, h); d.ellipse([a[0] - 3, a[1] - 3, a[0] + 3, a[1] + 3], outline=(255, 255, 0))
    ims.append(im)
o = Image.new("RGB", (1400, 800)); o.paste(ims[0], (0, 0)); o.paste(ims[1], (700, 0)); o.save(pre + "_joints.png")
