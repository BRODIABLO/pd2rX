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
