"""The Cube pages of the pd2rX wiki (BRODIABLO/Diablo#2075)."""

import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import content  # noqa: E402
from wiki.game import pages  # noqa: E402
from wiki.game.renderers import recipes as renderer  # noqa: E402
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
        cls.left_out = recipes.left_out(context.gen, cls.rows)
        cls.topic = recipes.build(context)
        cls.warnings = context.gen.warnings
        cls.entries = [entry for page in cls.topic["pages"] for entry in page["entries"]]

    def test_every_enabled_recipe_is_in_one_group_or_left_out_with_a_reason(self):
        shown = [line for entry in self.entries for line in entry["lines"]]
        self.assertEqual(sorted(shown), sorted({*shown}), "a row is counted in two groups")
        self.assertEqual({*shown} | {*self.left_out}, {row.line for row in self.rows})
        self.assertFalse({*shown} & {*self.left_out})
        self.assertTrue(all(self.left_out.values()))

    def test_an_ethereal_item_reaches_the_ethereal_corruption_rows(self):
        # BRODIABLO/Diablo#2181: the `eth` rows stand before the plain ones and take ethereal items only.
        self.assertEqual(self.warnings.get("corruption rows no item reaches", []), [])

    def test_a_recipe_that_never_matches_is_left_out(self):
        # The +5/+7 required level upgrades take the ingredients of an earlier row, which wins.
        never = {row.line for row in self.rows if row.mod == "levelreq"}
        self.assertEqual(never - {*self.left_out}, set())

    def table(self, title):
        return next(t for e in self.entries for t in e["tables"] if t["title"].removesuffix(" (pd2rX)") == title)

    def entry(self, name):
        return next(e for e in self.entries if e["name"] == name)

    def test_a_row_that_an_earlier_row_always_matches_is_left_out(self):
        # 2146: D2R's crafts, behind PD2R's ethereal and non-ethereal rows together. 2205: a Puzzle of fewer sockets.
        shadowed = {86, 2027, 2131, *range(2146, 2182), 2205, 2207, 2208, 2219, 2220}
        self.assertEqual(shadowed - {*self.left_out}, set())
        # Rows behind a row with a condition stay: it does not always match.
        conditional = {row.line for row in self.rows if row.op in ("16", "18")}
        self.assertEqual({line for line, why in self.left_out.items() if why == recipes.SHADOWED} & conditional, set())

    def test_portals_say_where_they_go_and_when(self):
        rows = {makes[0]: makes for _, makes in self.table("Open a portal")["rows"]}
        self.assertIn("Hell only", rows["Portal to Colossal Summit"])
        self.assertIn("Hell only", rows["Portal to Matron's Den, Forgotten Sands or Furnace of Pain"])
        self.assertIn("Portal to Uber Tristram", rows)
        self.assertEqual([line for line in texts(self.entries) if line.startswith("1 x ")], [])

    def test_a_ranged_socket_roll_says_the_base_caps_it(self):
        corruptions = next(page for page in self.topic["pages"] if page["title"] == "Corruptions")
        tables = [t for e in corruptions["entries"] for t in e["tables"]]
        self.assertEqual([line for line in texts(tables) if "1-6 sockets" in line], [])
        self.assertIn("Gains sockets: random, up to the base's maximum", set(texts(tables)))

    def test_the_vial_says_what_becomes_ethereal_and_what_is_refused(self):
        makes = [makes for _, makes in self.table("Vial of Lightsong")["rows"]]
        self.assertEqual({m[0] for m in makes}, {"Your Weapon, now Ethereal", "Your Armor, now Ethereal"})
        refused = {lines[0]: lines[1:] for lines in makes}
        self.assertEqual(refused["Your Weapon, now Ethereal"], [recipes.NOT_ETHEREAL])
        self.assertEqual(refused["Your Armor, now Ethereal"], [recipes.NOT_ETHEREAL_ARMOR])

    def test_rows_the_plugin_switches_on_are_shown(self):
        rerolled = self.table("Demonic Cube reroll")["rows"]
        self.assertEqual([needs[0].split()[0] for needs, _ in rerolled], ["Unique", "Set"])
        self.assertEqual(len(self.table("Raise the splash tier")["rows"]), 8)
        source = (ROOT / "plugin/core-rules/cube_rules.cpp").read_text(encoding="utf-8")
        for op in recipes.SWITCHED_ON:
            self.assertEqual(sum(row.op == op for row in self.rows), {"31": 16, "32": 8}[op])
        self.assertEqual(source.count("pd2rx::rowswitch::SwitchOn(context, g_tables,"), len(recipes.SWITCHED_ON))

    def test_crafted_helms_say_which_helms_are_refused(self):
        cells = [needs for e in self.entries for t in e["tables"] if t["head"][0] == "Item" for needs, *_ in t["rows"]]
        helms = [cell for cell in cells if "Helm" in str(cell)]
        self.assertTrue(helms)
        for cell in helms:
            self.assertEqual(cell, ["Magic or Rare Helm (not circlets)", recipes.NO_CIRCLETS])
        self.assertEqual([c for c in texts(cells) if "Rare or Magic" in c], [])

    def test_boots_gloves_and_belts_never_gain_sockets(self):
        for name in ("Boots", "Gloves", "Belts"):
            table = next(t for t in self.entry("Equipment Corruptions")["tables"] if t["title"] == name)
            self.assertNotIn("Gains sockets", [row[0] for row in table["rows"]], name)

    def test_no_set_quiver_is_offered(self):
        heads = [h for t in self.entry("Equipment Corruptions")["tables"] if t["title"] == "Quivers" for h in t["head"]]
        self.assertNotIn("Set, with sockets", heads)
        self.assertIn(649, self.left_out)

    def test_socket_counts_have_their_odds(self):
        tables = self.entry("Equipment Corruption Modifiers")["tables"]
        rows = next(t for t in tables if t["title"] == "Quivers")["rows"]
        self.assertTrue({"Gains sockets: 1 socket", "Gains sockets: 2 sockets"} <= {row[0] for row in rows})

    def test_no_noise_about_item_level_or_difficulty_numbers(self):
        self.assertNotIn("Item level: 100% of the item level",
                         [line for _, makes in self.table("Promote gems")["rows"] for line in makes])
        numbered = re.compile(r"difficulty (levels? )?[0-2]\b|\blevel 0\b", re.IGNORECASE)
        shipped = texts([[entry["tables"], entry.get("imported"), [c.get("text") for c in entry["corrections"]]]
                         for entry in self.entries])
        self.assertEqual([line for line in shipped if numbered.search(line)], [])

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


class InGameRows(unittest.TestCase):
    def test_every_row_ends_with_a_rule_that_shows_on_the_page(self):
        class Font:
            def wrap(self, text, width, size):
                return [text]

        column = pages.Column(Font())
        renderer.rows(column, [[["Key", "3 x Gem"], "Gem"], ["3 x Ring", "Amulet"]], pages.WHITE)
        rules = [child["fields"] for child in column.children if child["type"] == "RectangleWidget"]
        self.assertEqual([rule["color"] for rule in rules], [pages.CRIMSON] * 2)
        self.assertGreaterEqual(min(rule["rect"]["height"] for rule in rules), 3)


if __name__ == "__main__":
    unittest.main()
