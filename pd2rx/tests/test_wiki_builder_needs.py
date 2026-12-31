"""Shared builder needs of the item and pd2rX pages (BRODIABLO/Diablo#2222)."""

import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import check_wiki  # noqa: E402
from wiki import site  # noqa: E402
from wiki.game import pages  # noqa: E402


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


class ItemFiltering(unittest.TestCase):
    """The PD2 menu's "Item Filtering" opens our "Loot Filter" page (BRODIABLO/Diablo#2078)."""

    MENU = [{"title": "Info", "entries": [{"target": "Item Filtering", "label": "Item Filtering"}]}]

    def site_menu(self, *names):
        topic = {"title": "T", "kind": "runewords", "pages": [
            {"id": name, "title": name, "label": name, "wiki_page": None, "entries": []} for name in names]}
        content = {"topics": [topic], "imported_text": {"menu": self.MENU, "license": "x", "license_url": "x",
                                                        "sources": {title: {"url": "x", "revision": 1, "changed": "x"}
                                                                    for title in ("Main Page", "MediaWiki:Sidebar")}}}
        return site.render(content, ROOT)["index.html"].decode("utf-8")

    def test_the_website_menu_links_it_only_when_the_page_is_there(self):
        self.assertIn('<a href="Loot_Filter.html">Item Filtering</a>', self.site_menu("Loot Filter"))
        self.assertIn('<span class="no" title="Not built yet">Item Filtering</span>', self.site_menu("FAQ"))

    def menu(self, current, *names):
        every = [pages.Page(name, None, pages.slug(name), name, name, None) for name in names]
        font = mock.Mock(fit=lambda text, width, size: size)
        ours = (("Info", (("FAQ", "FAQ"), ("Item Filtering", "Item Filtering"))),
                ("pd2rX", (("Loot Filter", "Loot Filter"),)))
        with mock.patch.object(pages, "MENU", ours):
            return {node["name"]: node["fields"] for node in pages.menu_list(font, every, current)}

    def test_the_in_game_entry_opens_the_loot_filter_page(self):
        found = self.menu("FAQ", "FAQ", "Loot Filter")
        self.assertEqual("Item Filtering", found["GoLootFilter"]["textString"])
        self.assertIn("pd2rx-wiki/LootFilter", found["GoLootFilter"]["onClickMessage"])

    def test_on_the_loot_filter_page_only_its_own_group_is_open(self):
        found = self.menu("LootFilter", "FAQ", "Loot Filter")
        self.assertIn("Headpd2rX", found)
        self.assertNotIn("GoFAQ", found)
        self.assertNotIn("GoLootFilter", found)
        self.assertEqual(1, sum(name == "Active" for name in found))
