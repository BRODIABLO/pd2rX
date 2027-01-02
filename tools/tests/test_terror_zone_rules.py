"""Hell Terror Zones follow PD2's corrupted zones (BRODIABLO/Diablo#2401): one monster level, PD2's density per level."""
import json
import re
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]
# PD2's multiplier -> the levels that have it, read from ProjectDiablo.dll (0x1019a710, 0x1019b0e0), not from the header
PD2 = {
    1.0: (39, 125, 126, 127,),
    1.1: (78,),
    1.5: (74, 76, 77, 86, 87,),
    1.8: (46,),
    2.0: (12, 16, 56, 57, 58, 60, 62, 63, 64, 66, 67, 68, 69, 70, 71, 72, 83, 104, 105, 107, 110, 111, 113, 114, 121, 122, 123, 124,),
    2.2: (84, 85, 88, 89, 91, 115,),
    2.3: (106, 118,),
    2.5: (9, 10, 11, 13, 14, 27, 28, 37, 41, 47, 48, 49, 51, 55, 59, 61, 65, 108, 112, 117, 119, 131,),
    2.7: (18, 19, 116,),
    2.8: (5, 80,),
    3.0: (3, 7, 8, 21, 22, 23, 24, 25, 26, 32, 33, 42, 43, 44, 52, 53, 54, 81, 82, 90, 94, 95, 96, 97, 98, 99, 128, 129, 130,),
    3.2: (100,),
    3.3: (79,),
    3.4: (6,),
    3.5: (2, 4, 17, 38, 101, 102,),
    3.7: (92, 93,),
    4.0: (15, 29, 30, 31, 35,),
    4.5: (34, 36,),
}


class TerrorZoneRules(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        path = ROOT / "files/data/hd/global/excel/desecratedzones.json"
        self.config = json.loads(path.read_text(encoding="utf-8-sig"))["desecrated_zones"][0]
        header = (ROOT / "plugin/core-events/maps/terror_density.h").read_text(encoding="utf-8")
        self.density = {int(level): float(by) for level, by in re.findall(r"\{(\d+), ([\d.]+)f\}", header)}

    def test_hell_has_one_level_and_no_experience_bonus(self):
        for edition in ("expansion", "rotw"):
            hell = self.config["game_difficulties"][edition]["hell"]["defaults"]
            self.assertEqual((hell["bound_incl_min"], hell["bound_incl_max"], hell["boost_experience_percent"]), (85, 85, 0), edition)
        self.assertEqual(self.config["zone_duration_minutes"], 15)

    def test_only_levels_pd2_never_corrupts_have_no_multiplier(self):
        # 20 Forgotten Tower entrance, 45 Valley of Snakes, 50 Harem 1, 73 Duriel's Lair, 132 Worldstone Chamber
        terrorized = {part["level_id"] for group in self.config["zones"] for part in group["levels"]}
        self.assertEqual(terrorized - set(self.density), {20, 45, 50, 73, 132})

    def test_every_level_has_pd2s_multiplier(self):
        self.assertEqual(self.density, {level: by for by, levels in PD2.items() for level in levels})

    def test_the_raised_density_stays_under_the_engines_cap(self):
        # D2R cuts a level's MonDen to 10000 when it fills a room (0x50ae16)
        for row in data_tables.rows("levels"):
            by = self.density.get(int(row["Id"] or -1)) if row["Id"].isdigit() else None
            if by:
                self.assertLessEqual(int(row["MonDen(H)"] or 0) * by, 10000, row["Name"])

    def test_the_drop_odds(self):
        odds = {r["Treasure Class"]: r["Unique"] for r in data_tables.rows("treasureclassex")}
        self.assertEqual([odds[name] for name in ("Corrupted Zone", "lucc", "Corrupted Zone T1 Maps")], ["150", "2000", "450"])


if __name__ == "__main__":
    unittest.main()
