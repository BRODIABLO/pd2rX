"""The class skill pages of the wiki (BRODIABLO/Diablo#2070)."""

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx/tools"))

from wiki import content  # noqa: E402
from wiki.topics import _class_skills, class_skills, class_skills_ama_bow, class_skills_ama_passive  # noqa: E402

AMAZON = (class_skills, class_skills_ama_passive, class_skills_ama_bow)


class AmazonPages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        context = content.Context(ROOT, [], None, None)
        cls.pages = {page["id"]: {e["name"]: e for e in page["entries"]}
                     for module in AMAZON for page in module.build(context)["pages"]}

    def row(self, page, skill, label):
        return next(r["values"] for r in self.pages[page][skill]["rows"] if r["label"] == label)

    def test_three_pages_with_every_skill_of_their_tree(self):
        self.assertEqual({page: len(entries) for page, entries in self.pages.items()},
                         {"Javelin and Spear Skills": 10, "Passive and Magic Skills": 9,
                          "Bow and Crossbow Skills": 10})

    def test_rows_come_from_the_table(self):
        self.assertEqual(self.row("Javelin and Spear Skills", "Jab", "Mana Cost")[:3], ["1.5", "1.75", "2"])
        self.assertEqual(self.row("Bow and Crossbow Skills", "Magic Arrow", "Magic Damage (min)")[:3], ["2", "3", "5"])

    def test_percent_chance_rows_use_the_nested_rounding(self):
        self.assertEqual(self.row("Passive and Magic Skills", "Critical Strike", "Critical Strike +%")[0], "15")
        self.assertEqual(self.row("Passive and Magic Skills", "Dodge", "Dodge Chance +%")[1], "10")

    def test_radius_is_cut_to_one_decimal(self):
        values = self.row("Passive and Magic Skills", "Inner Sight", "Radius (yards)")
        self.assertEqual(values[0], "6.6")  # 10 subtiles, not 6.7

    def test_names_every_required_skill(self):
        skill = self.pages["Javelin and Spear Skills"]["Lightning Bolt"]
        context = content.Context(ROOT, [], None, None)
        tables = _class_skills.read_tables(context)
        self.assertEqual(_class_skills.required_skills(context, tables, tables["skills"]["Lightning Bolt"]),
                         "Jab [1], Poison Javelin [1], Power Strike [6]")
        self.assertEqual(skill["required_level"], 12)


class OnlyProvenStatements(unittest.TestCase):
    def test_an_unproven_statement_is_left_off_and_reported(self):
        context = content.Context(ROOT, [], None, None)
        tables = _class_skills.read_tables(context)
        title = "Javelin and Spear Skills"
        entry, row, desc = next(found for found in _class_skills.records(context, tables, _class_skills.PAGES[title])
                                if found[0]["name"] == "Jab")
        got = _class_skills.imported(context, tables, title, entry, row, desc,
                                     "* '''Attacks One Target 3 Times'''\n")
        self.assertEqual(got["notes"], [])
        self.assertIn("left off", context.report["differences"][0])


if __name__ == "__main__":
    unittest.main()
