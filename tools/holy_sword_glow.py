"""Build Holy Sword's white blade glow from D2R's own Colossal flame sword effect with AssetKit (BRODIABLO/Diablo#1868).

    python tools/holy_sword_glow.py <game folder>

The stock effect already lies along a blade held on R_weapon_attach. Its fire layers go; its soft glow, light and shell stay,
in white. Needs D2R_TOOLKIT, and MODKIT_CASCLIB when the toolkit has no built CascLib.
"""

import hashlib
import os
import sys
from pathlib import Path

SOURCE = "data/hd/vfx/particles/character/enemy/colossal1/vfx_colossal1_flamesword.particles"
TARGET = "data/hd/vfx/particles/overlays/paladin/holysword_glow.particles"
SOURCE_SHA256 = "05f17ef51b220f04012aaaa139f19a3efbd476f31230a5611e35bc874aad161a"
WHITE = "float4(0.92, 0.96, 1.0,"
FIRE = [0, 4, 5, 6]  # renderers: the flame mesh, the two flame billboards and the sparks
SHELL = 3
GLOW_ALPHA = ("* 0.009 + 0.03", "* 0.012 + 0.07")  # the soft glow's strength, stronger than under the flames
ORANGE = ("float4(1.0, 0.25015837, 0.0,", "float4(1.0, 0.587274, 0.33558264,")


def generate(source: bytes) -> bytes:
    digest = hashlib.sha256(source).hexdigest()
    if digest != SOURCE_SHA256:
        raise ValueError(f"unreviewed source effect {SOURCE} (SHA-256 {digest})")
    from assetkit.formats.hd_particles import ParticleFile
    from assetkit.fx import cbvm, graph, lang

    edits = [
        dict(op="enable", renderer=FIRE, on=False),
        dict(op="prop", renderer=SHELL, name="GradientRemap", value=False),
        dict(op="color", layer="light", index=2, value=[0.92, 0.96, 1.0, 1.0]),
    ]
    file = ParticleFile(graph.apply_edits(source, edits))
    updates = []
    for script in cbvm.scripts(file):
        text = lang.decompile(script)
        white = text.replace(*GLOW_ALPHA)
        for orange in ORANGE:
            white = white.replace(orange, WHITE)
        if white == text:
            continue
        result = lang.compile(white, base=script)
        result.obj = script.obj
        updates.append(result)
    if not updates:
        raise ValueError("no colour script found")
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
