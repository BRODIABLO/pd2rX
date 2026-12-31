import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))

from wiki import content  # noqa: E402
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


if __name__ == "__main__":
    unittest.main()
