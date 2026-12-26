"""The zone darkness data (BRODIABLO/Diablo#1472): Vincent's zone values, the looks and the shipped settings.

The generator needs a vanilla D2R extract, which CI does not have, so these tests read what it wrote.
"""
from __future__ import annotations

import csv
import json
import tomllib
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
EXCEL = REPO / "files/data/global/excel"
VIS = REPO / "files/data/hd/env/vis"
PLUGIN = REPO / "plugin/horror-night"

# level: (darkness, storm), the issue's table
ZONES = {
    1: (0, 0), 2: (0, 0), 39: (0, 0), 3: (10, 0), 4: (22, 15), 5: (45, 50), 17: (50, 25), 6: (60, 65), 7: (75, 75),
    26: (86, 85), 27: (94, 92), 32: (100, 100), 38: (100, 100),
    40: (0, 0), 41: (0, 0), 42: (0, 0), 43: (0, 0), 44: (0, 60), 45: (0, 60), 46: (100, 100),
    75: (0, 0), 76: (15, 20), 77: (35, 35), 78: (75, 55), 79: (82, 70), 80: (88, 80), 81: (92, 90), 82: (96, 95), 83: (100, 100),
    103: (100, 0), 104: (78, 44), 105: (85, 56), 106: (91, 68), 107: (96, 76), 108: (100, 80),
    109: (0, 15), 110: (0, 15), 111: (15, 25), 112: (30, 35), 117: (100, 90), 121: (100, 95), 120: (100, 100),
}


def light(name: str, entity: str) -> float:
    data = json.loads((VIS / f"{name}.json").read_text(encoding="utf-8"))
    found = next(e for e in data["entities"] if e["name"] == entity)
    return next(c for c in found["components"] if c["type"] == "DirectionalLightDefinitionComponent")["power"]


class ZoneDarkness(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        lines = (EXCEL / "d2rloader/horror-night/levels.tsv").read_text(encoding="utf-8").splitlines()
        cls.flags = lines[0].split("\t")
        cls.levels = {int(r["level"]): r for r in csv.DictReader(lines[1:], delimiter="\t")}

    def test_flags(self) -> None:
        self.assertIn("heartOfDarkness=1", self.flags)
        self.assertFalse([f for f in self.flags if f.startswith("cycle")])

    def test_zone_values(self) -> None:
        got = {i: (int(self.levels[i]["dark"]), int(self.levels[i]["storm"])) for i in ZONES}
        self.assertEqual(got, ZONES)

    def test_every_level_has_a_row(self) -> None:
        with (EXCEL / "levels.txt").open(encoding="latin-1", newline="") as f:
            ids = {int(r["Id"]) for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE) if r["Id"].isdigit()}
        self.assertEqual(set(self.levels), ids - {0})

    def test_a_calm_level_has_no_weather(self) -> None:
        for i, row in self.levels.items():
            if row["storm"] == "0" and row["town"] == "0":
                self.assertEqual((row["weather"], row["ash"] == "1", row["blizzard"] == "1", row["monsoon"] == "1"),
                                 ("0", False, False, False), i)

    def test_a_storm_level_has_a_storm(self) -> None:
        for i, row in self.levels.items():
            if row["storm"] != "0":
                self.assertTrue(row["weather"] != "0" or row["ash"] == "1", i)

    def test_the_dark_look_cuts_a_fifth_of_the_vanilla_night(self) -> None:
        # vanilla act1_outdoors_night: key 4.5, monster fill 30, monster back 4
        self.assertAlmostEqual(light("act1_outdoors_night", "global_key_light"), 3.6)
        self.assertEqual(light("act1_outdoors_night", "monster_fill_light"), 30)
        self.assertEqual(light("act1_outdoors_night", "monster_back_light"), 4)

    def test_the_flash_strength(self) -> None:
        self.assertEqual(light("act3_travincal_dawn1", "global_key_light"), 14)

    def test_storms_are_permanent_and_harmless(self) -> None:
        for name in ("horror-night.toml", "horror-night-advanced.toml"):
            config = tomllib.loads((PLUGIN / name).read_text(encoding="utf-8"))
            self.assertNotIn("cycle", config)
            self.assertTrue(config["weather"]["enabled"])
            for storm in ("rainstorm", "sandstorm", "monsoon", "ashstorm", "blizzard"):
                self.assertTrue(config[storm]["always"], storm)
            hazards = (config["storm"]["direct_hits"], config["sandstorm"]["devils"], config["ashstorm"]["meteor_hits"],
                       config["blizzard"]["ice_hits"])
            self.assertEqual(hazards, (False, False, False, False), name)


if __name__ == "__main__":
    unittest.main()
