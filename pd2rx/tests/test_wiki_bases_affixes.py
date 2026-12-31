import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))

from wiki import content  # noqa: E402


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


if __name__ == "__main__":
    unittest.main()
