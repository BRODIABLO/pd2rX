"""Build Holy Sword's white blade glow from D2R's own Colossal flame sword effect with AssetKit (BRODIABLO/Diablo#1868).

    python tools/holy_sword_glow.py <game folder>

The stock effect already lies along a blade held on R_weapon_attach. Its flame, spark and event layers are removed: a
layer that is only switched off still draws. Its soft glow, light and shell stay, in white, fitted to the blade. Needs D2R_TOOLKIT, and MODKIT_CASCLIB when the toolkit has no built CascLib.
"""

import hashlib
import os
import sys
from pathlib import Path

SOURCE = "data/hd/vfx/particles/character/enemy/colossal1/vfx_colossal1_flamesword.particles"
TARGET = "data/hd/vfx/particles/overlays/paladin/holysword_glow.particles"
SOURCE_SHA256 = "05f17ef51b220f04012aaaa139f19a3efbd476f31230a5611e35bc874aad161a"
FLAMES = ["FireMesh", "FireMain", "sparks", "EventRandPick", "EventDelay", "EventMultiplier"]
# every constant of the remaining scripts that changes; the look was chosen in game (BRODIABLO/Diablo#1868, run r3, version B)
SCRIPT_EDITS = {
    "* 0.8000001 + 4.0": "* 0.1 + 0.8",  # the glow's half width
    "(fast.noise(t8 + self._B) * 1.6000001 + 8.0) / t9": "4.0",  # its length, as a multiple of the width
    "* 0.009 + 0.03": "* 0.01 + 0.05",  # its strength
    "* 360.00003 + 1800.0": "* 100.0 + 900.0",  # the light's power
    "float4(1.0, 0.25015837, 0.0,": "float4(0.92, 0.96, 1.0,",  # orange to white
    "float4(1.0, 0.587274, 0.33558264, t2 *": "float4(0.92, 0.96, 1.0, 0.25 * t2 *",  # the shell: white and faint
}


def generate(source: bytes) -> bytes:
    digest = hashlib.sha256(source).hexdigest()
    if digest != SOURCE_SHA256:
        raise ValueError(f"unreviewed source effect {SOURCE} (SHA-256 {digest})")
    from assetkit.formats.hd_particles import ParticleFile
    from assetkit.fx import cbvm, graph, lang

    effect = graph.apply_edits(source, [dict(op="remove_layer", layer=name) for name in FLAMES])
    shell = [r.index for r in graph.load(effect).renderers if r.kind == "mesh"]
    effect = graph.apply_edits(effect, [
        dict(op="prop", renderer=shell, name="GradientRemap", value=False),
        dict(op="color", layer="light", index=2, value=[0.92, 0.96, 1.0, 1.0]),
    ])
    file = ParticleFile(effect)
    updates, missing = [], set(SCRIPT_EDITS)
    for script in cbvm.scripts(file):
        text = edited = lang.decompile(script)
        for old, new in SCRIPT_EDITS.items():
            if old in edited:
                missing.discard(old)
                edited = edited.replace(old, new)
        if edited != text:
            result = lang.compile(edited, base=script)
            result.obj = script.obj
            updates.append(result)
    if missing:
        raise ValueError(f"script text not found: {sorted(missing)}")
    return cbvm.write_scripts(file, updates)


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    sys.path.insert(0, os.environ["D2R_TOOLKIT"])
    from modkit.casc import Storage

    target = Path(__file__).resolve().parents[1] / "files" / TARGET
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(generate(Storage(sys.argv[1]).read("data:" + SOURCE)))
    print(target)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
