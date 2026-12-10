# assetkit.view with one addition: per-texture-set glow entities (src/glow_fx.py, named vfx_glow_s<k>: the torso with
# only set k's group, plus an object effect masked in set k's UVs) are drawn as the game draws them: set k's triangles
# a second time, additive, through mask k. The viewer attaches a layer only to a part with the same model file, so
# these entities were skipped; here each layer goes on the torso part and each torso draw (one per material group)
# keeps only the layer of its own set (its albedo is <stem>_s<k>_alb; set 0 has no _s suffix). General for multi-set units.
#   py -3 src/view_glow.py <assetkit.view args>       (src/look_wrap.py runs review look through it)
import re, sys, runpy
from assetkit.view import scene, gpu

_orig_load, _orig_draw = scene._load_definition, gpu.Renderer._prepare_draw
SET_RE = re.compile(r"_s(\d+)_alb\.texture$", re.I)


def _load_definition(vfs, logical, u, lod, track_effect, equipment=False):
    unit = _orig_load(vfs, logical, u, lod, track_effect, equipment)
    torso = next((p for p in unit.parts if getattr(p, "model_key", "").endswith("/torso.model")), None)
    for ent in u.get("entities", []):
        c = scene._components(ent)
        fx, name = c.get("ObjectEffectDefinitionComponent"), ent.get("name", "")
        if torso is None or not fx or not re.fullmatch(r"vfx_glow_s\d+", name):
            continue
        names, mask, strip = scene.pick_layer_textures(vfs, fx["filename"])
        if mask is None or strip is None:
            unit.notes.append("%s: no mask/strip; skipped" % name)
            continue
        torso.layers.append(scene.Layer(name, fx["filename"], scene.read_texture(vfs, mask),
                                        scene.read_texture(vfs, strip, srgb=True), {"mask": mask, "strip": strip, "named": len(names)}))
        unit.notes.append("%s: per-set glow layer on the torso (view_glow)" % name)
    return unit


def _prepare_draw(self, prep, part, m, tris, tx, *a, **k):
    mine = [L for L in part.layers if re.fullmatch(r"vfx_glow_s\d+", L.name)]
    if not mine:
        return _orig_draw(self, prep, part, m, tris, tx, *a, **k)
    alb = tx.get("AlbedoTexture")
    hit = SET_RE.search(alb.logical) if alb is not None else None
    s = int(hit.group(1)) if hit else 0
    keep = [L for L in part.layers if L not in mine or L.name == "vfx_glow_s%d" % s]
    saved, part.layers = part.layers, keep
    try:
        return _orig_draw(self, prep, part, m, tris, tx, *a, **k)
    finally:
        part.layers = saved


scene._load_definition = _load_definition
gpu.Renderer._prepare_draw = _prepare_draw
sys.argv = ["assetkit.view"] + sys.argv[1:]
runpy.run_module("assetkit.view", run_name="__main__")
