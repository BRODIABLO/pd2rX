"""Holy Sword's blade glow (BRODIABLO/Diablo#1868): the state names the overlay, whose effect follows the sword hand."""

import csv
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import holy_sword_glow  # noqa: E402
import pd2_table  # noqa: E402

sys.path.insert(0, str(pd2_table.toolkit(Path(__file__).resolve().parents[2])))
from assetkit.fx import graph  # noqa: E402

FILES = Path(__file__).resolve().parents[2] / "files"
EFFECT = holy_sword_glow.TARGET


def row(table, key):
    with open(FILES / f"data/global/excel/{table}.txt", encoding="latin-1", newline="") as f:
        return next(r for r in csv.DictReader(f, delimiter="\t") if next(iter(r.values())) == key)


class HolySwordGlow(unittest.TestCase):
    def test_state_shows_the_glow_and_keeps_the_white_tint(self):
        state = row("states", "holysword")
        self.assertEqual((state["overlay1"], state["itemtype"], state["itemtrans"]), ("holysword_glow", "2hsw", "bwht"))
        overlay = row("overlay", "holysword_glow")
        self.assertEqual((overlay["Character"], overlay["LoopWaitTime"]), ("paladin", "0"))
        # classic graphics keep the tint alone: no picture and no light around the player
        self.assertEqual((overlay["Filename"], overlay["InitRadius"], overlay["Radius"]), ("null", "0", "0"))

    def test_effect_follows_the_sword_hand(self):
        data = json.loads((FILES / "data/hd/overlays/paladin/holysword_glow.json").read_text("utf-8"))
        parts = {c["type"]: c for e in data["entities"] for c in e["components"]}
        self.assertEqual(parts["EntityAttachmentDefinitionComponent"]["targetbone"], "R_weapon_attach")
        self.assertEqual(parts["VfxDefinitionComponent"]["filename"], EFFECT)
        self.assertEqual([p["path"] for p in data["dependencies"]["particles"]], [EFFECT])
        self.assertTrue((FILES / EFFECT).is_file())

    def test_effect_has_no_flame_layer(self):
        """A flame layer that is only switched off still draws orange tongues along the blade."""
        layers = [(r.kind, r.layer) for r in graph.load((FILES / EFFECT).read_bytes()).renderers]
        self.assertEqual(layers, [("billboard", "glow"), ("light", "light"), ("mesh", "sword_heat_Shell")])

    def test_tool_refuses_an_unreviewed_source(self):
        """holy_sword_glow.py edits scripts by their text, so another game build's effect stops it."""
        with self.assertRaisesRegex(ValueError, "unreviewed source effect"):
            holy_sword_glow.generate(b"another build")


if __name__ == "__main__":
    unittest.main()
