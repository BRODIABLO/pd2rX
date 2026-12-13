"""Cold spectral-blue version of the Fire Golem's flame gradient (T_FX_flame_gradient_07, RGBA8 256x16):
keeps the native ramp's luminance curve and alpha, maps it onto deep blue -> blue -> cyan -> pale cyan (hero_vfx.png)."""
import sys, numpy as np
from pathlib import Path
from PIL import Image
from assetkit.view import casc
from assetkit.formats import d2r_texture as t
W = Path(__file__).resolve().parents[1]
r = casc.from_site()
fmt, w, h, lv = t.read_texture(r.find('data/hd/vfx/textures/gradient/T_FX_flame_gradient_07.texture')); r.close()
nat = np.frombuffer(lv[0], np.uint8).reshape(h, w, 4).astype(float)
lum = (nat[..., :3] @ [.2126, .7152, .0722]) / 255
lum = (lum - lum.min()) / (lum.max() - lum.min())
keys = np.array([[0, 0, 0, 0], [.14, 0, 0, 0], [.35, 20, 60, 200], [.65, 40, 140, 255], [.85, 63, 184, 255], [1, 135, 216, 255]], float)
out = np.empty_like(nat)
for c in range(3): out[..., c] = np.interp(lum, keys[:, 0], keys[:, c + 1])
out[..., 3] = nat[..., 3]
out = out.round().clip(0, 255).astype(np.uint8)
(W / 'vfx').mkdir(exist_ok=True)
t.write_rgba(W / 'vfx/rathma_flame_gradient.texture', out, 1)
Image.fromarray(np.vstack([nat.astype(np.uint8)] * 4 + [out] * 4)).resize((512, 128), Image.NEAREST).save(W / 'vfx/gradient_native_vs_blue.png')
print('fmt', fmt, w, h, 'lum ends', lum[0, 0].round(3), lum[0, -1].round(3))
