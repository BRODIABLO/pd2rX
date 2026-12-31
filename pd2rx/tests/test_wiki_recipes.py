"""The Cube pages of the pd2rX wiki (BRODIABLO/Diablo#2075)."""

import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import content  # noqa: E402
from wiki.topics import recipes  # noqa: E402

# Items whose drop rates are not published: BRODIABLO/Diablo#837 changes them.
NO_RATE = re.compile(r"key of|prime evil soul|demonic essence|puzzle|demonic cube|vial|mirror|jawbone|lucion|rune|gambl|shard",
                     re.IGNORECASE)
RATE = re.compile(r"drop.*(\d%|\b1 in \d|\d/\d)|(\d%|\b1 in \d|\d/\d).*drop", re.IGNORECASE)


def texts(value):
    if isinstance(value, str):
        yield value
    elif isinstance(value, dict):
        for child in value.values():
            yield from texts(child)
    elif isinstance(value, list | tuple):
        for child in value:
            yield from texts(child)


class CubePages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        corrections = content.load_corrections(ROOT / "pd2rx/wiki/corrections")
        context = content.Context(ROOT, corrections, None, None)
        cls.rows = recipes.cube_rows(context)
        cls.left_out = recipes.left_out(cls.rows)
        cls.topic = recipes.build(context)
        cls.entries = [entry for page in cls.topic["pages"] for entry in page["entries"]]

    def test_every_enabled_recipe_is_in_one_group_or_left_out_with_a_reason(self):
        shown = [line for entry in self.entries for line in entry["lines"]]
        self.assertEqual(sorted(shown), sorted({*shown}), "a row is counted in two groups")
        self.assertEqual({*shown} | {*self.left_out}, {row.line for row in self.rows})
        self.assertFalse({*shown} & {*self.left_out})
        self.assertTrue(all(self.left_out.values()))

    def test_a_recipe_that_never_matches_is_left_out(self):
        # The +5/+7 required level upgrades take the ingredients of an earlier row, which wins.
        never = {row.line for row in self.rows if row.mod == "levelreq"}
        self.assertEqual(never - {*self.left_out}, set())

    def test_item_types_that_share_a_recipe_share_a_row(self):
        for entry in self.entries:
            for table in entry["tables"]:
                if table["title"] in recipes.BY_ITEM_TYPE:
                    seen = [(tuple(needs[1:]), makes[0].partition(", ")[2]) for needs, makes in table["rows"]
                            if needs[0].startswith(("Unsocketed", "Basic", "Exceptional"))]
                    self.assertEqual(len(seen), len(set(seen)), table["title"])
        upgrades = "\n".join(texts([entry for entry in self.entries if entry["name"] == "Upgrading Recipes"]))
        for bonus in ("Staff: +20% Faster Cast Rate", "Bow Quiver: +8 to Maximum Damage",
                      "Spiked Shield: Attacker Takes Damage of [64-84]"):
            self.assertIn(bonus, upgrades)

    def test_no_drop_rate_that_is_about_to_change_is_shown(self):
        self.assertEqual([text for text in texts(self.entries) if RATE.search(text) and NO_RATE.search(text)], [])


if __name__ == "__main__":
    unittest.main()
