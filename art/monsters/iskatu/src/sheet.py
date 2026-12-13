"""Join animsheet_bl.py frames into one image: a row per mode, frames left to right (event frames boxed in red).

  py -3 sheet.py monster.json frames_dir out.png [cell_px]
"""
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw

M = json.load(open(sys.argv[1])); src = Path(sys.argv[2]); cell = int(sys.argv[4]) if len(sys.argv) > 4 else 150
modes = list(M["modes"].items())
cols = max(int(m["frames"]) for _, m in modes)
o = Image.new("RGB", (60 + cols * cell, len(modes) * cell), (20, 20, 22))
d = ImageDraw.Draw(o)
for r, (mode, m) in enumerate(modes):
    d.text((8, r * cell + cell // 2), mode, fill=(230, 230, 230))
    ev = {int(k) for k in m.get("events", {})}
    for i in range(int(m["frames"])):
        im = Image.open(src / ("%s_%02d.png" % (mode, i))).convert("RGB").resize((cell, cell))
        o.paste(im, (60 + i * cell, r * cell))
        if i in ev:
            d.rectangle([60 + i * cell, r * cell, 60 + (i + 1) * cell - 1, (r + 1) * cell - 1], outline=(255, 40, 40), width=3)
o.save(sys.argv[3])
print("sheet", o.size)
