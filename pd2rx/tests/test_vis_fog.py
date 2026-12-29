"""No shipped HD lighting file may run D2R's volumetric fog pass (BRODIABLO/Diablo#1875)."""
from pathlib import Path
import re
import unittest

VIS = Path(__file__).resolve().parents[2] / "files/data/hd/env/vis"
DENSITY = re.compile(r'"fogDensity"\s*:\s*(-?[0-9][0-9.eE+-]*)')
REASON = ("a fogDensity above 0 runs D2R's fog pass, which leaves a freed surface in the table that "
          "Options > Video reads and can crash the game (BRODIABLO/Diablo#1875); use the depth and "
          "height fog values instead")


class VisFog(unittest.TestCase):
    def test_no_lighting_file_sets_a_fog_density(self):
        values = {}
        for path in VIS.rglob("*.json"):
            for found in DENSITY.findall(path.read_text("utf-8-sig")):
                values.setdefault(path.relative_to(VIS).as_posix(), []).append(float(found))
        self.assertIn("ui_frontend_charactercreate.json", values, "the scan read no lighting file")
        self.assertEqual({name: found for name, found in values.items() if max(found) > 0}, {}, REASON)


if __name__ == "__main__":
    unittest.main()
