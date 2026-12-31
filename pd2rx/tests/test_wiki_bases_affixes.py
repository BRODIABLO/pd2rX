import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))

from wiki import content  # noqa: E402
from wiki.game import font, pages as game  # noqa: E402
from wiki.game.renderers import tables  # noqa: E402
from wiki.topics import _bases_affixes  # noqa: E402


class Pages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        built, _ = content.build(ROOT, [])
        cls.pages = {page["id"]: page for topic in built["topics"] for page in topic["pages"]}

    def names(self, page):
        return {entry["name"] for entry in self.pages[page]["entries"]}

    def test_bases_runes_and_gems_are_listed(self):
        self.assertIn("Hand Axe", self.names("Item Bases"))
        self.assertIn("Old Book", self.names("Item Bases"))
        self.assertTrue({"Ber", "Perfect Topaz"} <= self.names("Runes"))

    def test_every_affix_page_has_rows_and_tables_are_closed(self):
        entries = self.pages["Item Affixes"]["entries"]
        self.assertTrue(entries)
        self.assertEqual(sum("first" in e for e in entries), sum("last" in e for e in entries))

    def test_wiki_tables_and_markup_become_lines(self):
        body = ("<noinclude>About the wiki page.</noinclude>\n{{Clickable button|x}}\n"
                "; 1-2 total affixes\n{| class=\"wikitable\"\n|+ Threshold:\n! Item Level !! Item Types\n"
                "|-\n! 65+\n| Armor\n|}\n{|\n! Level !! 1 Affix !! 2 Affixes\n|-\n! 1-30\n| 40% || -\n|}\n"
                "* one\n** two\n<math>x</math>")
        self.assertEqual(_bases_affixes.lines(body), [
            (0, "1-2 total affixes"), (0, "Threshold:"), (1, "Item Level 65+: Armor"),
            (1, "Level 1-30: 1 Affix 40%"), (1, "one"), (2, "two")])

    def test_stat_lines_read_as_a_player_reads_them(self):
        context = content.Context(ROOT, [], None, None)
        stats = lambda *cells, level=1: _bases_affixes.stats(context, list(cells), level)  # noqa: E731
        self.assertEqual(stats(("cold-min", "0", "6", "6"), ("cold-max", "0", "10", "10"), ("cold-len", "0", "60", "60")),
                         ["Adds 6-10 Cold Damage (2.4 second chill)"])
        self.assertEqual(stats(("pois-min", "0", "101", "101"), ("pois-max", "0", "101", "101"),
                               ("pois-len", "0", "152", "152")), ["+60 Poison Damage over 6 Seconds"])
        self.assertEqual(stats(("sock", "3", "", "")), ["Socketed (3)"])
        self.assertEqual(stats(("charged", "Teleport", "-30", "-6"), level=48),
                         ["Level [2-6] Teleport ([37-52] Charges)"])
        self.assertEqual(stats(("charged", "Lower Resist", "-28", "6")), ["Level 6 Lower Resist (49 Charges)"])

    def test_no_raw_property_reaches_a_page(self):
        for page in ("Item Bases", "Item Affixes", "Runes"):
            for entry in self.pages[page]["entries"]:
                text = " ".join([*entry["row"], *entry.get("notes", [])])
                self.assertNotRegex(text, r"%[+ds]|length:|item_num|map_|-\d+ Charges|\[parameter|\[roll")

    def test_the_explanations_stand_above_the_tables_in_game(self):
        note = {"depth": 0, "checked": True, "corrected": False}
        page = {"label": "Item Bases", "title": "Item Bases", "imported_intro": [
            {"heading": "General", "blocks": [
                {**note, "text": "First statement, " + "long enough to wrap " * 20},
                {**note, "text": "Ours now.", "corrected": True},
                {**note, "text": "A list entry.", "depth": 1},
                {**note, "text": "Nobody proved this.", "checked": False}]},
            {"heading": "Item Base Tables", "blocks": []}],
            "entries": [{"name": "Hand Axe", "group": "Axes", "head": [["Name", 1]], "row": ["Hand Axe"],
                         "notes": [], "first": True, "last": True}]}
        column = tables.page(font.load(ROOT), {}, page)[3]
        texts = [c["fields"] for c in column.children if "text" in c["fields"]]
        shown = "\n".join(f["text"] for f in texts)
        order = ["General", "First statement", "Ours now.", "- A list entry.", "Item Base Tables", "Axes", "Hand Axe"]
        self.assertEqual(sorted(order, key=shown.index), order)
        self.assertNotIn("Nobody proved this.", shown)
        ours = next(f for f in texts if "Ours now." in f["text"])
        self.assertEqual(ours["style"]["fontColor"], game.GREEN)
        first = next(f for f in texts if f["text"].startswith("First statement"))
        self.assertGreater(len(first["text"].splitlines()), 1)
        tops = [f["rect"]["y"] + f["rect"]["height"] for f in texts]
        self.assertLessEqual(max(tops), column.y)


if __name__ == "__main__":
    unittest.main()
