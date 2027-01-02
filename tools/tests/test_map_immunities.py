"""Map immunities (#3122): the committed map rows and strings are what tools/map_immunities.py builds."""
import sys
import unittest
from pathlib import Path

import data_tables

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import map_immunities


class MapImmunities(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_committed_data_is_up_to_date(self):
        for path, new in map_immunities.build().items():
            self.assertEqual(path.read_bytes(), new, f"{path.name}: run py -3 tools/map_immunities.py")

    def test_every_map_item_has_its_levels_monsters(self):
        pools = map_immunities.pools()
        self.assertEqual(sorted(pools), [f"m{i:02}" for i in range(1, 41)])
        misc = {r["code"]: r for r in data_tables.rows("misc")}
        for code, (_entry, monsters) in pools.items():
            self.assertTrue(monsters, code)
            self.assertEqual(misc[code]["spelldescstr"], f"MapTier{code}")
        self.assertIn("lernaeanhydra2", pools["m21"][1])  # a swapped boss
        self.assertIn("DemonRoadBoss", pools["m27"][1])  # a boss only the DS1 places
        self.assertIn("ImperialPalaceBoss", pools["m36"][1])  # a later level of a multi-level map
        self.assertIn("ZharTheMad", pools["m33"][1])
        # a DS1's preset ids go by the act in its header, not the level's (act V for these two)
        self.assertIn("SkovosBoss", pools["m14"][1])  # an act I DS1
        self.assertNotIn("BastionBoss", pools["m38"][1])  # an act III DS1, whose id is BastionBoss in act V
        void = next(monsters for level, monsters in pools.values() if level == map_immunities.OUTER_VOID)
        self.assertIn("BastionBoss", void)
        self.assertNotIn("frogdemon1", void)
        self.assertNotIn("baboon4Ash", pools["m33"][1])  # Zhar's hub lists a pool but spawns none (NumMon 0)

    def test_line_keeps_100_and_up_of_all_six_damage_types(self):
        mon = {"a": {"ResCo(H)": "130", "ResFi(H)": "75", "ResLi(H)": "100", "ResPo(H)": "99", "ResMa(H)": "105",
                     "ResDm(H)": ""},
               "b": {"ResCo(H)": "50", "ResFi(H)": "125", "ResLi(H)": "0", "ResPo(H)": "", "ResMa(H)": "0",
                     "ResDm(H)": "115"}}
        self.assertEqual(map_immunities.line({"a", "b"}, mon),
                         "Immunities: \xffc3C130\xffc0, \xffc1F125\xffc0, \xffc9L100\xffc0, \xffc;M105\xffc0, "
                         "\xffc7Ph115\xffc0")
        self.assertEqual(map_immunities.line({"b"}, {"b": {**mon["b"], "ResFi(H)": "99", "ResDm(H)": "99"}}), "")


if __name__ == "__main__":
    unittest.main()
