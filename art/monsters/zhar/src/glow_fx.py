# Zhar's self-lit layer (look review 1: eyes, staff crystal and chest reliquary must visibly glow). D2R ignores the
# material's EmissiveIntensity (knowledge/hd-graphics.md E14); glowing monsters draw their own skinned model a second
# time, additive, through an object effect with a mask in the model's UV layout (s5_glow.py, the Fire Golem's effect).
# s5_glow assumes one UV atlas; Zhar has three texture sets whose UVs overlap, so one mask cannot address them. Here
# each glowing set gets its own entity whose model is the torso with only that set's topology group (same vertices,
# skin and material, so its normal draw coincides with the torso's), and its own effect with that set's mask.
# Run after `author hd` (src/hd_wrap.py). General for any multi-set unit (sets and colours below are Zhar's).
#   ASSETKIT_M3D_MONSTER=monster.json py -3 src/glow_fx.py stage/overlay [--models]
import os
import json, sys
from pathlib import Path
import numpy as np
from PIL import Image
from assetkit.formats import d2r_texture, d2r_mesh
from assetkit.monster3d import common, s5_glow

W = Path(os.environ["ZHAR_RUN"])
SETS = {0: "body", 1: "head", 2: "staff"}        # texture set index -> build/glow_<name>.png (src/calib_zhar.py)
RGB = [200, 170, 255]                            # violet-white, the concept's eye / crystal glow
GAIN = 0.85                                      # restrained (brief: restrained emissives)
MSIZE = 1024

out = Path(sys.argv[1])
MODELS_ONLY = sys.argv[2:3] == ['--models']   # rebuild only glow_s*_lod*.model from new torso LODs (masks, effects, unit kept)
m = common.need_monster(); name, folder = common.NAME, common.FOLDER
tex_dir, fx_dir = common.MONSTER["vfx_textures"], common.MONSTER["vfx_particles"]
unit_path = out / common.UNIT_JSON
unit = json.loads(unit_path.read_text(encoding="utf-8"))
unit["entities"] = [e for e in unit["entities"] if not e["name"].startswith("vfx_glow_")]
dep = unit["dependencies"]
model_tmpl = next(c for e in unit["entities"] if e["name"] == "entity_torso"
                  for c in e["components"] if c["type"] == "ModelDefinitionComponent")
src = s5_glow.source_path().read_bytes()
report = {"source": str(s5_glow.source_path()), "rgb": RGB, "gain": GAIN, "sets": {}}
for k, nm in SETS.items():
    if MODELS_ONLY:
        mask = np.full((1, 1), 255, np.uint8)
    else:
        mask = np.asarray(Image.open(W / "build" / ("glow_%s.png" % nm)).convert("L").resize((MSIZE, MSIZE), Image.BILINEAR))
        mask = np.round(mask.astype(np.float32) * (1.0 if nm == "head" else GAIN)).astype(np.uint8)   # eyes: tiny at x1, full gain
    if (mask > 64).sum() == 0:
        continue
    # the set's own model: every LOD of the torso with set k's topology group only
    tris = []
    for lod in range(5):
        g, tree = d2r_mesh.load_model(out / folder / ("torso_lod%d.model" % lod))
        n = 0
        for me in tree["Meshes"]:
            topo = me["PrimaryTopology"]
            keep = [gr for gr in topo["Groups"] if int(gr["MaterialIndex"]) == k]
            n += sum(int(gr["TriCount"]) for gr in keep)
            topo["Groups"] = keep
        d2r_mesh.write_model(g, tree, out / folder / ("glow_s%d_lod%d.model" % (k, lod)))
        tris.append(n)
    if not tris[0]:
        raise SystemExit("set %d has no triangles in LOD0" % k)
    if MODELS_ONLY:
        continue
    mask_rel = "%s/%s_glow_s%d_mask.texture" % (tex_dir, name, k)
    strip_rel = "%s/%s_glow_s%d_strip.texture" % (tex_dir, name, k)
    fx_rel = "%s/%s_glow_s%d.particles" % (fx_dir, name, k)
    (out / mask_rel).parent.mkdir(parents=True, exist_ok=True)
    d2r_texture.write_bc4(out / mask_rel, mask, int(np.log2(MSIZE)) + 1)
    strip = np.zeros((16, 256, 4), np.uint8); strip[...] = RGB + [255]
    d2r_texture.write_rgba(out / strip_rel, strip, 1)
    data, done = s5_glow.effect(src, "data/" + mask_rel, "data/" + strip_rel, keep_dead=True)
    (out / fx_rel).parent.mkdir(parents=True, exist_ok=True)
    (out / fx_rel).write_bytes(data)
    mdl = dict(model_tmpl, name="vfx_glow_s%d_ModelDefinition" % k, filename="data/%s/glow_s%d.model" % (folder, k))
    fx = {"type": "ObjectEffectDefinitionComponent", "name": "vfx_glow_s%d_ObjectEffectDefinition" % k,
          "filename": "data/" + fx_rel, "isWarlockWeaponVfx": False}
    unit["entities"].append({"type": "Entity", "name": "vfx_glow_s%d" % k, "id": 4100000000 + 17 * k + 3, "components": [mdl, fx]})
    dep["objecteffects"] = [d for d in dep.get("objecteffects", []) if d["path"] != "data/" + fx_rel] + [
        {"path": "data/" + fx_rel, "dependency": ""}]
    dep["models"] = [d for d in dep.get("models", []) if d["path"] != "data/%s/glow_s%d.model" % (folder, k)] + [
        {"path": "data/%s/glow_s%d.model" % (folder, k)}]                 # listed without the LOD suffix, as torso.model
    dep["textures"] = [t for t in dep["textures"] if t["path"] not in ("data/" + mask_rel, "data/" + strip_rel)] + [
        {"path": "data/" + mask_rel}, {"path": "data/" + strip_rel}]
    report["sets"][nm] = {"set": k, "lod_triangles": tris, "mask_texels_over_half": int((mask > 127).sum()),
                          "mask": mask_rel, "particles": fx_rel, **{a: b for a, b in done.items() if a != "off"}}
if MODELS_ONLY:
    sys.exit(print("GLOWFX models only"))
unit_path.write_text(json.dumps(unit, separators=(",", ":")), encoding="utf-8")
(W / "build" / "glow_fx.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
print("GLOWFX", json.dumps(report))
