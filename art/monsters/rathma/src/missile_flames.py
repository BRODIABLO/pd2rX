"""Build Rathma's HD missile variants with AssetKit and the installed game's CASC."""
from copy import deepcopy
import json
from pathlib import Path

from assetkit.fx import graph
from assetkit.view import casc

HD = Path(__file__).resolve().parents[4] / "files/data/hd"
GRADIENT = "data/hd/vfx/textures/m3d/rathmaBone/rathmaBone_flame_gradient.texture"
MODELS = {
    "rathmafiremedium": "rathma_fire_medium",
    "rathmafiresmall": "rathma_fire_small",
    "rathmafiredot": "rathma_fire_dot",
    "rathma_fissurecrack_1": "rathma_fissure",
}


def write(path, data):
    path.write_bytes(json.dumps(data, separators=(",", ":")).encode())


def variant(root, source, name, shared=False):
    unit = json.loads(root.find(f"data/hd/missiles/{source}.json").read_bytes())
    unit["name"] = name
    unit["entities"] = unit["entities"][:2]  # root and default effect
    default = unit["entities"][1]
    original = default["components"][1]["filename"]
    target = f"data/hd/vfx/particles/missiles/rathma/{source}.particles"
    data = root.find(original).read_bytes()
    effect = graph.load(data)
    ramps = {s: GRADIENT for s in effect.strings if "/T_FX_flame_gradient_" in s}
    edits = [dict(op="texture", replace=ramps)]
    for layer in effect.layers:
        if layer.name in ("light", "aboveGroundLight", "underLight"):
            color, = layer.colors
            r, g, b, a = color["value"]
            edits.append(dict(op="color", layer=layer.name, index=color["index"], value=[b, g, r, a]))
    path = HD / target.removeprefix("data/hd/")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(graph.apply_edits(data, edits))
    deps = unit["dependencies"]
    deps["particles"] = [{"path": target}]
    deps["textures"].append({"path": GRADIENT})
    if shared:
        # Nihlathak casts RathmaDeath. Preserve native fire for it and all unknown sources.
        deps["particles"].append({"path": original})
        for i, skill in enumerate(("RathmaBoneSpear", "RathmaTeethNova"), 1):
            entity = deepcopy(default)
            entity["id"] += i
            entity["name"] = skill
            entity["components"][1]["filename"] = target
            entity["components"][2]["sourceSkill"] = skill
            unit["entities"].append(entity)
    else:
        default["components"][1]["filename"] = target
    write(HD / "missiles" / (name + ".json"), unit)


if __name__ == "__main__":
    root = casc.from_site()
    try:
        variant(root, "ground_fire_medium", MODELS["rathmafiremedium"], shared=True)
        variant(root, "ground_fire_small", MODELS["rathmafiresmall"], shared=True)
        variant(root, "ground_fire_medium", MODELS["rathmafiredot"])
        variant(root, "expansion_eruption_crack", MODELS["rathma_fissurecrack_1"])
    finally:
        root.close()
    mapping = HD / "missiles/missiles.json"
    write(mapping, json.loads(mapping.read_bytes()) | MODELS)
