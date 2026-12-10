# Glow zones (eyes, staff crystal, reliquary glass) unoccluded and non-metal in each set's ORM after calib --recal
# (the self-lit layer itself is src/glow_fx.py), and the hood cavity's occlusion lifted to >= 0.9 (look review 1: the
# face sank into the hood's AO). Zhar only (build/glow_<set>.png, build/occlift_<set>.png from src/calib_zhar.py).
# py -3 glow_orm.py
import os
import numpy as np
from PIL import Image
W = os.environ["ZHAR_RUN"]
for nm, pre in (("body", ""), ("head", "set1_"), ("staff", "set2_")):
    o = Image.open(W + "texture/%sorm.png" % pre).convert("RGB"); a = np.asarray(o).copy()
    g = np.asarray(Image.open(W + "build/glow_%s.png" % nm).resize(o.size, Image.NEAREST)) > 127
    lift = np.asarray(Image.open(W + "build/occlift_%s.png" % nm).resize(o.size, Image.NEAREST)) > 127
    a[lift, 0] = np.maximum(a[lift, 0], 230)
    a[g, 0] = 255; a[g, 2] = 0
    Image.fromarray(a).save(W + "texture/%sorm.png" % pre)
    print(nm, "glow texels", int(g.sum()), "occlusion lifted", int(lift.sum()))
