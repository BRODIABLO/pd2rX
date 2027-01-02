"""The Mercenaries page of the wiki (BRODIABLO/Diablo#2076)."""

import json
import unittest
from types import SimpleNamespace

from test_wiki_zones_monsters import CHECKOUT, CORRECTIONS, HAS_TEXT, context
from wiki.game.renderers import zones_monsters as game
from wiki.site import zones_monsters as site
from wiki.topics import _zones_monsters_maps as maps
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
        for kept in ("amulet and two rings.", "either kind of quiver", "level 80 or above",
                     "66% pierce", "HP: 40 Def: 62 Resist: 83", "[[pd2rX Mercenaries]]",
                     "Barbarian helms", "the kill counts 300%", "gain less damage per level than in the original",
                     "Iron Wolves have no change", "Attack Rating per level are as in the original",
                     "set bonuses when they wear several items of the same set",
                     "no mana and their skills cost none", "it is not doubled.",
                     "their Physical Damage Reduction lowers it further",
                     "with a bow and a crossbow of the same base speed"):
            self.assertIn(kept, self.shown)
        for gone in ("improved AI", "summon skills", "is doubled",
                     "Scaling", "advanced character", "further reduced", "MercAuras", "exiledagain", "regardless of which difficulty they're",
                     "Def: 18 "):
            self.assertNotIn(gone.lower(), self.shown.lower())


class NestedListTests(unittest.TestCase):
    BLOCK = maps.text_blocks("* Parent\n** Child\n* Next")

    def test_a_sub_item_keeps_its_level(self):
        self.assertEqual(self.BLOCK, [{"type": "ul", "items": ["Parent", "Child", "Next"], "levels": [1, 2, 1]}])
        self.assertEqual(maps.text_blocks("* A\n* B"), [{"type": "ul", "items": ["A", "B"]}])

    def test_the_site_nests_it(self):
        added = []
        page = SimpleNamespace(add=added.append, heading=lambda *a, **k: None)
        site.render(page, {"level": 2, "title": "T", "blocks": self.BLOCK}, None)
        self.assertIn("<ul><li>Parent<ul><li>Child</li></ul></li><li>Next</li></ul>", "".join(added))

    def test_the_game_indents_it(self):
        widest = SimpleNamespace(width=lambda text, size: len(text) * size // 2, wrap=lambda text, width, size: [text],
                                 fit=lambda text, width, size: size)
        _menu, _label, _title, column = game.page(widest, {"title": "M"}, {"id": "M", "label": "M", "title": "M",
            "entries": [{"level": 2, "title": "T", "blocks": self.BLOCK}]})
        left = {w["fields"]["text"]: w["fields"]["rect"]["x"] for w in column.children
                if w.get("fields", {}).get("text", "").startswith("- ")}
        self.assertGreater(left["- Child"], left["- Parent"])
        self.assertEqual(left["- Next"], left["- Parent"])


if __name__ == "__main__":
    unittest.main()
