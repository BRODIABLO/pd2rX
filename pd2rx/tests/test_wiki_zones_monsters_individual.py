"""The "Individual Maps" half of the Maps page (BRODIABLO/Diablo#2076)."""

import csv
import json
import re
import unittest

from test_wiki_zones_monsters import CHECKOUT, HAS_TEXT, ROOT, context, zones_monsters

PAGE = "Individual Maps"


def map_items():
    """The codes m01 to m40 as misc.txt holds them."""
    with open(ROOT / "files/data/global/excel/misc.txt", encoding="latin-1", newline="") as table:
        return sorted(row["code"] for row in csv.DictReader(table, delimiter="\t")
                      if re.fullmatch(r"m\d\d", row["code"]))


@unittest.skipUnless(HAS_TEXT, "the wiki checkout is not here")
class IndividualMapTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.context = context(CHECKOUT)
        [page] = [page for page in zones_monsters.build(cls.context)["pages"] if page["id"] == PAGE]
        cls.entries = {entry["name"]: entry for entry in page["entries"]}

    def test_every_map_item_has_its_monster_table(self):
        codes = {zones_monsters.individual.map_code(self.context, name)
                 for name, entry in self.entries.items() if any(b["type"] == "grid" for b in entry["blocks"])}
        self.assertEqual(len(map_items()), 40)
        self.assertEqual(sorted(codes - {None}), map_items())

    def test_each_correction_is_applied_once(self):
        mine = [entry for entry in self.context.entries if entry.get("page") == PAGE]
        applied = [line for line in self.context.report["applied"] if line.startswith(f"{PAGE} / ")]
        flagged = [line for line in self.context.report["flagged"] if line.startswith(f"{PAGE} / ")]
        self.assertTrue(mine)
        self.assertEqual((len(applied), flagged), (len(mine), []))

    def test_drop_rates_that_will_change_stay_off(self):
        text = str([entry["blocks"] for entry in self.entries.values()])
        for word in ("Puzzlebox", "Puzzlepiece", "Puzzle"):
            self.assertNotIn(word, text)

    def test_unique_map_attributes_come_from_the_item_row(self):
        items = next(b["items"] for b in reversed(self.entries["City of Ureh"]["blocks"]) if b["type"] == "ul")
        self.assertIn("Monsters have [10-20]% Chance of Open Wounds", items)
        self.assertNotIn("Monsters have [15-25]% Increased Maximum Life", items)


class ReviewTests(unittest.TestCase):
    @unittest.skipUnless(HAS_TEXT, "needs the pinned pd2rX-wiki checkout")
    def test_the_unsettled_urn_minions_are_off(self):
        page = zones_monsters.build(context(CHECKOUT))["pages"]
        self.assertNotIn("Evil Urns", json.dumps(page))


if __name__ == "__main__":
    unittest.main()
