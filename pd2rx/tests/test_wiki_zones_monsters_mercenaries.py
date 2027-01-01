"""The Mercenaries page of the wiki (BRODIABLO/Diablo#2076)."""

import json
import unittest

from test_wiki_zones_monsters import CHECKOUT, CORRECTIONS, HAS_TEXT, context
from wiki.topics import _zones_monsters_mercenaries as mercenaries

OURS = [e for e in json.loads(CORRECTIONS.read_text(encoding="utf-8")) if e["page"] == mercenaries.PAGE]


class NumberTests(unittest.TestCase):
    def test_stats_come_from_hireling(self):
        built = context()
        rogue = mercenaries.stat_rows(built, 1)
        self.assertEqual([row[0] for row in rogue], [str(level) for level in range(2, 99)])
        by_level = {row[0]: row[1:] for row in rogue}
        self.assertEqual(by_level["2"], ["40", "7", "34", "43", "0", "0"])  # life has a floor of 40
        self.assertEqual(by_level["67"][:2] + by_level["67"][-1:], ["900", "744", "121"])
        self.assertEqual(mercenaries.stats_at(built, 1, 36, difficulty=3), (40, 62, 83))

    def test_one_table_stands_for_every_type_of_an_act(self):
        built = context()
        for act, _name in mercenaries.ACTS:
            rows = [r for r in mercenaries.hireable(built) if r["Act"] == str(act)]
            stats = {tuple(r[c] for c in ("Level", "Difficulty", *mercenaries.STAT_COLUMNS)) for r in rows}
            self.assertEqual(len(stats), len({(r["Level"], r["Difficulty"]) for r in rows}), act)


@unittest.skipUnless(HAS_TEXT, "the wiki text is not checked out")
class TextTests(unittest.TestCase):
    def setUp(self):
        self.context = context(CHECKOUT)
        self.page = mercenaries.page(self.context)
        self.entries = {e["name"]: e for e in self.page["entries"]}
        self.shown = json.dumps([e["blocks"] for e in self.page["entries"]], ensure_ascii=False)

    def test_each_correction_is_applied_once(self):
        self.assertGreater(len(OURS), 15)
        mine = [kind for kind in ("applied", "flagged")
                for line in self.context.report[kind] if line.startswith("Mercenaries /")]
        self.assertEqual(mine, ["applied"] * len(OURS))

    def test_every_mercenary_type_is_present(self):
        for _act, name in mercenaries.ACTS:
            [grid] = [b for b in self.entries[name]["blocks"] if b["type"] == "grid"]
            self.assertEqual(len(grid["rows"]), 98, name)
        offered = {(r["Act"], r["HireDesc"]) for r in mercenaries.hireable(self.context)}
        [auras] = [b for b in self.entries["Aura Changes"]["blocks"] if b["type"] == "table"]
        self.assertEqual(len(auras["rows"]) - 1, len(offered))

    def test_corrected_statements_show_and_open_ones_are_off(self):
        for kept in ("amulet and two rings. {pd2rX}", "either kind of quiver", "level 80 or above",
                     "66% pierce", "HP: 40 Def: 62 Resist: 83", "[[pd2rX Mercenaries]]"):
            self.assertIn(kept, self.shown)
        for gone in ("improved AI", "summon skills", "set bonuses", "is doubled", "Barbarian helms", "Gold Find",
                     "Scaling", "less damage per level", "advanced character", "breakpoints", "mana cost",
                     "further reduced", "MercAuras", "exiledagain", "regardless of which difficulty they're",
                     "Def: 18 "):
            self.assertNotIn(gone.lower(), self.shown.lower())


if __name__ == "__main__":
    unittest.main()
