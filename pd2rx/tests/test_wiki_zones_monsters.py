"""The Zones page of the wiki (BRODIABLO/Diablo#2076)."""

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx/tools"))

from wiki import content  # noqa: E402
from wiki.topics import zones_monsters  # noqa: E402


class ZonesTests(unittest.TestCase):
    def test_every_zone_is_listed_under_its_act_and_an_empty_act_is_act_1(self):
        topic = zones_monsters.build(content.Context(ROOT, [], None, None))
        entries = {e["name"]: e["rows"] for e in topic["pages"][0]["entries"]}
        self.assertEqual(list(entries), [f"Act {n}" for n in range(1, 6)])
        self.assertIn("Blood Moor", [row[0] for row in entries["Act 1"]])
        self.assertNotIn("Rogue Encampment", [row[0] for row in entries["Act 1"]])

    def test_a_tree_without_levels_has_no_page(self):
        fixture = ROOT / "pd2rx/tests/fixtures/wiki/root"
        self.assertEqual(zones_monsters.build(content.Context(fixture, [], None, None))["pages"], [])


if __name__ == "__main__":
    unittest.main()
