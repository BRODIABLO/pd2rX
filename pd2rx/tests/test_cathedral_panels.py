"""The painted Horadric Cube and Sacrifice Altar panels: compressed art, and layouts that line up with it (BRODIABLO/Diablo#2102)."""
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "pd2rx/tools"), str(ROOT / "tools")]
import build_altar_panel  # noqa: E402
import build_cube_reliquary  # noqa: E402
import panel_bc3  # noqa: E402


def widgets(path):
    text = re.sub(r",(\s*[}\]])", r"\1", (ROOT / path).read_text("utf-8-sig"))
    return {child["name"]: child["fields"] for child in json.loads(text)["children"]}


class CathedralPanels(unittest.TestCase):
    def test_the_shipped_art_is_the_registered_painting(self):
        for builder in (build_altar_panel, build_cube_reliquary):
            with self.subTest(builder.__name__), tempfile.TemporaryDirectory() as raw:
                builder.build(Path(raw))
                panel_bc3.check(Path(raw), ROOT, builder.ART / "outputs.json")

    def test_the_cube_layouts_line_up_with_the_painting(self):
        spec = json.loads(build_cube_reliquary.SPEC.read_text("utf-8"))
        for name, panel in spec["panels"].items():
            with self.subTest(name):
                kids = widgets(panel["layout"])
                art = kids["background"]["filename"].replace("\\", "/").replace("PANEL/", "panel/", 1)
                self.assertEqual(f"files/data/hd/global/ui/{art}.sprite", panel["sprite"])
                self.assertEqual([kids["grid"]["rect"][k] for k in "xy"], panel["grid_origin"])
                self.assertEqual([kids["convert"]["rect"][k] for k in "xy"], panel["button_rect"][:2])


if __name__ == "__main__":
    unittest.main()
