"""The alternate skins rule's table (plugin/core-rules/item/alt_skins.cpp) against the tables, the sprites and the odds."""

import csv
import re
import unittest
from fractions import Fraction
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RULE = ROOT / "plugin/core-rules/item/alt_skins.cpp"
ORMUS = ROOT / "plugin/core-rules/item/ormus.cpp"
EXCEL = ROOT / "files/data/global/excel"
SPRITES = ROOT / "files/data/hd/global/ui/items"
SKIN = re.compile(r'\{(true|false), "((?:[^"\\]|\\.)*)", (\d+), (\d+), Pick::(\w+),\s*\{([^}]*)\}\}')
ORMUS_SKILL = re.compile(r"\{(\d+), ([012])\}")

# Base 1-in-N per item, before the two 25% boosts: PD2's 23 uniques at PD2's N, and Vincent's 7 additions.
ODDS = {
    "Mang Song's Lesson": 40, "Earthshifter": 50, "Herald of Zakarum": 50, "Giantskull": 60, "Ribcracker": 60,
    "Headhunter's Glory": 60, "Wartraveler": 60, "Stormspire": 60, "The Grandfather": 60, "Ormus' Robes": 60,
    "Medusa's Gaze": 80, "Guardian Angel": 80, "Stormshield": 90, "Buriza-Do Kyanon": 100, "Harlequin Crest": 110,
    "Fleshripper": 110, "Shaftstop": 130, "Fenris": 140, "String of Ears": 140, "The Spirit Shroud": 140,
    "Chance Guards": 160, "Venom Grip": 160, "Hellslayer": 160,
    "Shadowdancer": 50, "Arachnid Mesh": 80, "Natalya's Shadow": 80, "Bloodraven's Charge": 100, "Ravenlore": 100,
    "Crainte Vomir": 160, "Hexfire": 160,
}


def skins():
    text = RULE.read_text(encoding="utf-8")
    rows = []
    for kind, name, rid, base, pick, sprites in SKIN.findall(text):
        rows.append({
            "set": kind == "true", "name": name.replace("\\'", "'"), "id": int(rid), "base": int(base), "pick": pick,
            "sprites": re.findall(r'"([^"]+)"', sprites),
        })
    return rows


def rows_by_name(table, column="index"):
    with open(EXCEL / table, encoding="utf-8", newline="") as f:
        names = [r[column] for r in csv.DictReader(f, delimiter="\t") if r[column] != "Expansion"]
    ids = {}
    for i, name in enumerate(names):
        ids.setdefault(name, i)
    return ids


class AltSkinTable(unittest.TestCase):
    def test_counts(self):
        rows = skins()
        self.assertEqual(len(rows), 30)
        self.assertEqual(sum(len(r["sprites"]) for r in rows), 33)
        self.assertEqual(len({(r["set"], r["name"]) for r in rows}), 30)

    def test_ids_match_the_rows_by_name(self):
        uniques, sets = rows_by_name("uniqueitems.txt"), rows_by_name("setitems.txt")
        for r in skins():
            with self.subTest(r["name"]):
                self.assertEqual((sets if r["set"] else uniques).get(r["name"]), r["id"])

    def test_every_sprite_ships_both_files_and_is_registered(self):
        register = (ROOT / "pd2rx/customizations/alt-skins.toml").read_text(encoding="utf-8")
        for r in skins():
            for sprite in r["sprites"]:
                with self.subTest(sprite):
                    for suffix in (".sprite", ".lowend.sprite"):
                        rel = f"files/data/hd/global/ui/items/{sprite}{suffix}"
                        self.assertTrue((ROOT / rel).is_file(), rel)
                        if "/pd2rx_alt_" in rel:  # pd2r_alt_* are PD2R's own files (synpoox/pd2-resurrected#3481)
                            self.assertIn(f'file = "{rel}"', register)
                    self.assertIn(sprite.split("/")[0], ("armor", "weapon"))  # the resolver adds this folder itself

    def test_picks(self):
        for r in skins():
            with self.subTest(r["name"]):
                expected = {"The Grandfather": "Random", "Ormus' Robes": "Element"}.get(r["name"], "Fixed")
                self.assertEqual(r["pick"], expected)
                self.assertEqual(len(r["sprites"]), {"Random": 2, "Element": 3, "Fixed": 1}[expected])
        ormus = next(r for r in skins() if r["name"] == "Ormus' Robes")
        self.assertEqual([s.rsplit("_", 1)[1] for s in ormus["sprites"]], ["fire", "cold", "lightning"])

    def test_odds(self):
        rule = RULE.read_text(encoding="utf-8")
        self.assertIn("constexpr uint32_t RollScale = 64, RollHits = 100;", rule)
        self.assertIn("RandomBelow(seed, static_cast<uint32_t>(skin->baseN) * RollScale) >= RollHits", rule)
        by_name = {r["name"]: r["base"] for r in skins()}
        self.assertEqual(by_name, ODDS)  # every item, no extra
        # two 25% boosts: 1 in N becomes 1.25 * 1.25 / N = 1.5625 / N; a hit is roll < 100 out of N * 64
        self.assertEqual(Fraction(100, 64), Fraction(5, 4) ** 2)


class OrmusElements(unittest.TestCase):
    def test_map_covers_ormus_skills_by_element(self):
        listed = re.search(r"SorceressSkills\[\] = \{([^}]*)\}", ORMUS.read_text(encoding="utf-8")).group(1)
        ormus = [int(s) for s in listed.split(",")]
        block = re.search(r"OrmusSkills\[\]\[2\] = \{(.*?)\};", RULE.read_text(encoding="utf-8"), re.S).group(1)
        mapped = {int(s): int(e) for s, e in ORMUS_SKILL.findall(block)}
        self.assertEqual(sorted(mapped), sorted(ormus))
        with open(EXCEL / "skills.txt", encoding="utf-8", newline="") as f:
            rows = [r for r in csv.DictReader(f, delimiter="\t") if r["skill"] != "Expansion"]
        element = {"fire": 0, "cold": 1, "ltng": 2}
        for skill, sprite in mapped.items():
            with self.subTest(skill=rows[skill]["skill"]):
                self.assertEqual(element[rows[skill]["EType"]], sprite)


class ShinyStat(unittest.TestCase):
    def test_stat_and_property_rows(self):
        self.assertEqual(rows_by_name("itemstatcost.txt", "Stat").get("item_shiny_appearance"), 396)
        with open(EXCEL / "properties.txt", encoding="utf-8", newline="") as f:
            prop = next(r for r in csv.DictReader(f, delimiter="\t") if r["code"] == "shiny-appearance")
        self.assertEqual(prop["stat1"], "item_shiny_appearance")


if __name__ == "__main__":
    unittest.main()
