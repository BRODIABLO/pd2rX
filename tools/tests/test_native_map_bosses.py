"""plugin/core-events/maps/native_area.h's map bosses (#2421): each swap's monstats row is PD2's boss for that level.
A row id counts the data rows without the `Expansion` divider, as the game loads them (baalcrab's *hcIdx 544)."""
import re
import unittest
from pathlib import Path

import data_tables

HEADER = (Path(__file__).resolve().parents[2] / "plugin/core-events/maps/native_area.h").read_text("utf-8")
IMPERIAL = int(re.search(r"ImperialBossRoom = (\d+);", HEADER).group(1))
# (native level, placeholder): PD2's boss there, named from PD2 s14-alliance's raw MonStats (the PD2 row its swap
# branch spawns), never from the header's own comments
BOSSES = {
    (171, "PlaceholderA"): "lernaeanhydra2",
    (172, "PlaceholderA"): "SiegeBoss",
    (173, "PlaceholderA"): "SewerBoss",
    (174, "PlaceholderA"): "ArcaneBoss",
    (175, "PlaceholderA"): "unravelerboss",
    (176, "PlaceholderA"): "baalminionboss",
    (176, "PlaceholderB"): "griswoldmap",
    (177, "PlaceholderA"): "megademonboss",
    (178, "PlaceholderA"): "IceBoss",
    (179, "PlaceholderA"): "MarketBoss",
    (180, "PlaceholderA"): "torajanBoss",
    (181, "PlaceholderA"): "BastionBoss",
    (182, "PlaceholderA"): "ThroneBoss",
    (183, "PlaceholderA"): "TombBoss",
    (184, "PlaceholderA"): "CowBoss",
    (185, "PlaceholderA"): "act2hireTraitorBoss",
    (186, "PlaceholderA"): "archerBoss",
    (187, "PlaceholderA"): "spiderboss",
    (188, "PlaceholderA"): "CanyonBoss",
    (190, "PlaceholderA"): "fingermageboss",
    (191, "PlaceholderA"): "doomknight3LibraryBoss",
    (192, "PlaceholderA"): "westmarchMapBoss",
    (193, "PlaceholderA"): "leoricMapBoss",
    (195, "PlaceholderA"): "siegebeastMapBoss",
    (196, "PlaceholderA"): "AshenBoss",
    (197, "PlaceholderA"): "ZharTheMad",
    (198, "PlaceholderA"): "ZharMiniBossBaboon",
    (199, "PlaceholderA"): "ZharMiniBossCantor",
    (200, "PlaceholderA"): "ZharMiniBossBigHead",
    (202, "PlaceholderA"): "WarlordMiniBossShaman",
    (203, "PlaceholderA"): "WarlordOfBlood",
    (203, "PlaceholderB"): "demonpillar",
    (203, "PlaceholderC"): "WarlordMiniBossDefiler",
    (204, "PlaceholderA"): "Rakanoth",
    (205, "PlaceholderA"): "Iskatu",
    (207, "PlaceholderA"): "KanemithBoss",
    (210, "PlaceholderA"): "ImperialPalaceMiniBoss",
    (211, "PlaceholderA"): "TortureHallsBoss",
    (213, "PlaceholderA"): "UrehHydra",
    (213, "PlaceholderB"): "UrehRanger",
    (213, "PlaceholderC"): "CityofUrehMiniBoss",
    (214, "PlaceholderA"): "CityofUrehBoss",
    (215, "PlaceholderA"): "DjinnLightBoss",
    (216, "PlaceholderA"): "DjinnDarkBoss",
    (217, "PlaceholderA"): "DjinnLightBoss",
    (218, "PlaceholderA"): "NaKrulBoss",
    (219, "PlaceholderA"): "KyovoshadBoss",
    (220, "PlaceholderA"): "TombEventBoss",
    (221, "PlaceholderA"): "PoisonedWellBoss",
    (222, "PlaceholderA"): "DarkTempleBoss",
    (223, "PlaceholderA"): "DescentBoss",
    (IMPERIAL, "PlaceholderA"): "ImperialPalaceBossJerhyn",
    (IMPERIAL, "PlaceholderB"): "ImperialPalaceBoss",
    (IMPERIAL, "PlaceholderC"): "ImperialPalaceBossMinion",
    (IMPERIAL, "PlaceholderMon"): "ImperialPalaceBossMinion",
}


def monstats_ids():
    return [r["Id"] for r in data_tables.rows("monstats") if r["Id"] != "Expansion"]


class NativeMapBosses(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.ids = monstats_ids()

    def test_row_ids_skip_the_expansion_divider(self):
        self.assertEqual(self.ids.index("baalcrab"), 544)

    def test_every_swap_boss_is_pd2s_boss(self):
        got = {}
        for level, ph, row in re.findall(r"\{(\w+), (\w+), (\d+)\},", HEADER):
            got[(IMPERIAL if level == "ImperialBossRoom" else int(level), ph)] = int(row)
        self.assertEqual(set(got), set(BOSSES))
        for key, name in BOSSES.items():
            with self.subTest(key):
                self.assertEqual(self.ids[got[key]], name)

    def test_essence_boss_sets_by_pd2_monstats_name(self):
        # ProjectDiablo.dll initializers 0x10199350, 0x10199430, 0x10199510, and 0x101995d0.
        expected = (
            ("megademonboss", "unravelerboss", "IceBoss", "TombBoss", "torajanBoss",
             "act2hireTraitorBoss", "spiderboss", "westmarchMapBoss", "doomknight3LibraryBoss", "PoisonedWellBoss"),
            ("ArcaneBoss", "ThroneBoss", "SewerBoss", "archerBoss", "CanyonBoss", "AshenBoss",
             "lernaeanhydra2", "TortureHallsBoss", "DarkTempleBoss", "DescentBoss"),
            ("baalminionboss", "BastionBoss", "CowBoss", "SiegeBoss", "MarketBoss", "leoricMapBoss",
             "DemonRoadBoss", "SkovosBoss"),
            ("fingermageboss", "siegebeastMapBoss", "KanemithBoss"),
        )
        for group, names in zip("ABCD", expected, strict=True):
            with self.subTest(group=group):
                ids = re.search(rf"MaterialBosses{group}\[\] = \{{([^}}]+)\}};", HEADER).group(1)
                self.assertEqual(tuple(self.ids[int(i)] for i in ids.split(",")), names)

    def test_placeholders_and_hydra(self):
        consts = dict(re.findall(r"\b(Placeholder\w|PlaceholderMon|LernaeanHydra1) = (\d+)", HEADER))
        want = {"PlaceholderA": "lesserhydra1", "PlaceholderB": "lesserhydra2", "PlaceholderC": "lesserhydra3",
                "PlaceholderMon": "monhydra1", "LernaeanHydra1": "lernaeanhydra1"}
        self.assertEqual(set(consts), set(want))
        for k, name in want.items():
            with self.subTest(k):
                self.assertEqual(self.ids[int(consts[k])], name)


if __name__ == "__main__":
    unittest.main()
