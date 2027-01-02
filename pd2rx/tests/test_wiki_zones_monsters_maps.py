"""The general half of the Maps page (BRODIABLO/Diablo#2076)."""

import csv
import json
import unittest

from test_wiki_zones_monsters import CHECKOUT, HAS_TEXT, ROOT, context, zones_monsters

EXCEL = ROOT / "files/data/global/excel"


def live_affixes():
    """Every map affix row a map can roll, read straight from the two tables."""
    for name in ("magicprefix", "magicsuffix"):
        with open(EXCEL / f"{name}.txt", encoding="latin-1", newline="") as table:
            for row in csv.DictReader(table, delimiter="\t"):
                types = {row[f"itype{i}"] for i in range(1, 5)}
                if types & {"t1m", "t2m", "t3m", "t4m"} and row["spawnable"] == "1" and int(row["frequency"] or 0):
                    yield row


def shown(row, code):
    for i in (1, 2, 3):
        if row[f"mod{i}code"] == code:
            low, high = sorted(abs(int(row[f"mod{i}{end}"])) for end in ("min", "max"))
            return str(low) if low == high else f"{low}-{high}"
    return "-"


def maps_page(built):
    [page] = [page for page in zones_monsters.build(built)["pages"] if page["id"] == "Maps"]
    return {entry["name"]: entry for entry in page["entries"]}


class AffixTests(unittest.TestCase):
    def test_every_live_map_affix_row_is_one_line_of_its_grid(self):
        built = context()
        blocks = maps_page(built)["Affixes"]["blocks"]
        grids = [block["rows"][1:] for block in blocks if block["type"] == "grid"]
        self.assertEqual(len(grids), 2)
        for rare, grid in zip((True, False), grids):
            wanted = []
            for row in live_affixes():
                if (row["rare"] == "1") != rare:
                    continue
                name = built.gen.tr(row["Name"], row["Name"]).removeprefix("of the ").removeprefix("of ")
                wanted.append([shown(row, code) for code in
                               ("map-glob-density", "map-play-addxp", "map-play-mag-gold%")] + [name])
            self.assertGreater(len(wanted), 80)
            # a family goes by its first band's name, so the lines are matched on their three bonuses
            self.assertEqual(sorted(line[3:] for line in grid), sorted(line[:3] for line in wanted))
            self.assertLessEqual({line[0] for line in grid}, {line[3] for line in wanted})

    def test_every_grid_name_is_explained_and_the_added_monsters_are_the_games(self):
        blocks = maps_page(context())["Affixes"]["blocks"]
        key, monsters = [block["rows"] for block in blocks if block["type"] == "table"]
        explained = {row[0]: row[2] for row in key[1:]}
        for block in blocks:
            if block["type"] == "grid":
                self.assertLessEqual({line[0] for line in block["rows"][1:]}, set(explained))
        self.assertEqual(explained["Rampant"], "Map contains Minions of Destruction")
        self.assertEqual(explained["Tangerine"], "Monsters have X% Lightning Absorb")
        self.assertEqual(len(monsters), 10)
        self.assertIn("Minion of Destruction", [row[0] for row in monsters])


class GameGridTests(unittest.TestCase):
    def test_a_long_table_goes_on_in_a_further_box_under_its_head(self):
        from wiki.game import pages
        from wiki.game.renderers import zones_monsters as renderer

        class Font:
            def width(self, text, size):
                return len(text) * size / 2

            def fit(self, _text, _width, size):
                return size

        column = pages.Column(Font())
        renderer.grid(column, [["Affix", "X"], *([f"n{i}", "1"] for i in range(100))])
        texts = [w["fields"]["text"].split("\n") for w in column.children if w["type"] == "TextBoxWidget"]
        names = texts[::2]
        self.assertTrue(all(box[0] == "Affix" and len(box) <= renderer.ROWS for box in names))
        self.assertEqual([line for box in names for line in box[1:]], [f"n{i}" for i in range(100)])


@unittest.skipUnless(HAS_TEXT, "needs the pinned pd2rX-wiki checkout")
class MapsTextTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.entries = maps_page(context(CHECKOUT))
        cls.said = json.dumps([entry["blocks"] for entry in cls.entries.values()])

    def test_the_sections_of_the_general_half(self):
        self.assertEqual(list(self.entries),
                         ["General Info", "Map Events", "Map Modification", "Affixes", "Immunes"])

    def test_statements_a_check_still_decides_stay_off(self):
        for text in ("often incorrect", "transform into their",
                     "Shrieking Terrors", "Shrieking Terror", "Act 5 Nightmare",
                     "New map"):
            self.assertNotIn(text, self.said)

    def test_the_rare_map_averages_are_pd2rx_values(self):
        for text in ("+66% density, +11% experience, +53%", "+78% density, +14% experience, +93%",
                     "+107% density, +20% experience, +150%", "PD2's T1 to T3 averages are up to 1 point higher"):
            self.assertIn(text, self.said)
        self.assertNotIn("+85% density", self.said)

    def test_the_vault_states_its_super_chests(self):
        self.assertIn("15-20 super chests", self.said)

    def test_the_standard_of_heroes_has_no_source(self):
        self.assertIn("Standard of Heroes", self.said)
        self.assertNotIn("Uber Ancients", self.said)

    def test_the_recipe_tables_keep_their_shared_cells(self):
        rows = [block["rows"] for block in self.entries["Map Modification"]["blocks"] if block["type"] == "table"]
        orbs, ears, recipes = rows
        self.assertEqual([len(row) for row in orbs], [4] * len(orbs))
        self.assertEqual([len(row) for row in ears], [3] * 9)
        by_name = {row[0]: row for row in orbs}
        self.assertEqual(by_name["Infused Arcane Orb"][2], by_name["Arcane Orb"][2])
        self.assertIn("Deal +40% Damage (+20% on magic maps)", by_name["Orb of Fortification"][2])
        self.assertEqual(recipes[0], ["Ingredients", "Result"])

    def test_a_corrected_sentence_is_not_doubled_and_each_lead_in_stands_before_its_table(self):
        self.assertNotIn("Each invader Each invader", self.said)
        blocks = self.entries["Map Modification"]["blocks"]
        self.assertTrue(blocks[-2]["text"].startswith("Additional Map Recipes"))
        self.assertNotIn(".;", self.said)

    def test_no_footnote_reads_as_bold_markup(self):
        notes = [b["text"] for b in self.entries["Immunes"]["blocks"] if b["type"] == "p"]
        self.assertIn("(**) Map with no monster immunities", notes)
        self.assertEqual([text for text in notes if text.startswith("*")], [])

    def test_the_immunity_chart_holds_the_corrected_cells(self):
        [grid] = [b for b in self.entries["Immunes"]["blocks"] if b["type"] == "grid"]
        chart = {row[0]: row[1:] for row in grid["rows"][1:]}
        self.assertEqual(chart["Ruins of Viz-Jun"], ["T1", "115", "-", "-", "-", "120", "-"])
        self.assertEqual(chart["Ashen Plains"][-2], "120")


@unittest.skipUnless(HAS_TEXT, "needs the pinned pd2rX-wiki checkout")
class ReviewTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.blocks = maps_page(context(CHECKOUT))["Map Modification"]["blocks"]
        cls.shown = json.dumps(cls.blocks)

    def test_the_orb_says_one_thing_about_rarity(self):
        self.assertNotIn("lowest rarity", self.shown)
        self.assertIn("always a Normal map", self.shown)

    def test_the_ears_are_the_cube_rows(self):
        [ears] = [b["rows"] for b in self.blocks if b["type"] == "table" and len(b["rows"][0]) == 3]
        with open(EXCEL / "cubemain.txt", encoding="latin-1", newline="") as table:
            rows = [r for r in csv.DictReader(table, delimiter="\t")
                    if r["enabled"] == "1" and r["description"].startswith("map + ear ")]
        self.assertEqual(len(ears) - 1, len(rows))
        with open(EXCEL / "properties.txt", encoding="latin-1", newline="") as table:
            rare = {r["code"] for r in csv.DictReader(table, delimiter="\t") if r["stat1"] == "map_glob_monsterrarity"}
        rare.add("map-glob-monsterrarity")
        for row in rows:  # every ear gives it, most through their own ear-drops property
            self.assertTrue(rare & set(row.values()), row["description"])
        [warlock] = [row for row in ears if "Warlock" in row[0]]
        self.assertIn("{{pd2rx:new}}", warlock[0])
        for line in ("+8% of Physical Damage as extra Magic Damage",
                     "-10% Attack and Cast Speed"):
            self.assertIn(line, warlock[2])
        [shared] = [b["text"] for b in self.blocks if b.get("text", "").startswith("Shared by all ears")]
        self.assertNotIn("Monster Rarity", warlock[2])
        self.assertIn("+10% Monster Rarity", shared)
        self.assertNotIn("first level", shared)
        self.assertIn("+100% Increased Health", shared)


@unittest.skipUnless(HAS_TEXT, "needs the pinned pd2rX-wiki checkout")
class EventLineTests(unittest.TestCase):
    def test_a_map_events_description_stands_on_its_own_indented_line(self):
        block = next(b for b in maps_page(context(CHECKOUT))["Map Events"]["blocks"] if b["type"] == "ul")
        at = next(i for i, item in enumerate(block["items"]) if item.startswith("Darkness itself"))
        self.assertTrue(block["items"][at].endswith("these lands..."))
        self.assertTrue(block["items"][at + 1].startswith("A Dark Wanderer"), block["items"][at + 1])
        self.assertEqual(block["levels"][at:at + 2], [1, 2])

    def test_gheeds_items_keep_their_base(self):
        shown = str(maps_page(context(CHECKOUT))["Map Events"]["blocks"])
        self.assertIn("sells up to 5 unidentified unique items", shown)
        self.assertIn("buying it never upgrades it.", shown)


if __name__ == "__main__":
    unittest.main()
