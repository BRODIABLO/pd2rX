"""Shared builder needs of the item and pd2rX pages (BRODIABLO/Diablo#2222)."""

import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import check_wiki  # noqa: E402


class Covers(unittest.TestCase):
    def test_an_entrys_covers_give_new_recipes_a_page(self):
        built = {"topics": [{"title": "Recipes", "pages": [{"id": "Recipes", "entries": [
            {"name": "Socketing", "covers": ["Helm -> Socketed Helm"]}]}]}]}
        new = {("recipe", key): key for key in ("helm -> socketed helm", "Ring -> Amulet")}
        with tempfile.TemporaryDirectory() as repo:
            failures, _notes = check_wiki.uncovered(Path(repo), built, new)
        self.assertEqual(1, len(failures), failures)
        self.assertIn("Ring -> Amulet", failures[0])


class FixtureRoot(unittest.TestCase):
    def test_wiki_md_names_the_tables_the_fixture_root_lacks(self):
        excel = ROOT / "pd2rx/tests/fixtures/wiki/root/files/data/global/excel"
        text = " ".join((ROOT / "pd2rx/docs/wiki.md").read_text(encoding="utf-8").split())
        for table in ("cubemain", "uniqueitems", "setitems", "sets", "monstats", "charstats", "levels",
                      "magicprefix", "magicsuffix", "propertygroups"):
            self.assertFalse((excel / f"{table}.txt").exists(), table)
            self.assertIn(f"`{table}`", text)
        self.assertIn("a topic returns no pages there", text)
