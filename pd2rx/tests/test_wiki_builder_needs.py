"""Shared builder needs of the item and pd2rX pages (BRODIABLO/Diablo#2222)."""

import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import check_wiki  # noqa: E402
import item_database as db  # noqa: E402
from wiki import content, release, site, snapshot  # noqa: E402
from wiki.game.renderers import recipes as game_recipes  # noqa: E402
from wiki.game import font, pages  # noqa: E402
from wiki.game.groups import MENU  # noqa: E402
from wiki.properties import Properties  # noqa: E402
from wiki.site import recipes as site_recipes  # noqa: E402
from wiki.site import skills as site_skills  # noqa: E402
from wiki.topics import recipes  # noqa: E402


class Covers(unittest.TestCase):
    def test_an_entrys_covers_give_new_recipes_a_page(self):
        built = {"topics": [{"title": "Recipes", "pages": [{"id": "Recipes", "entries": [
            {"name": "Socketing", "covers": ["Helm -> Socketed Helm"]}]}]}]}
        new = {("recipe", key): key for key in ("helm -> socketed helm", "Ring -> Amulet")}
        with tempfile.TemporaryDirectory() as repo:
            failures, _notes = check_wiki.uncovered(Path(repo), built, new)
        self.assertEqual(1, len(failures), failures)
        self.assertIn("Ring -> Amulet", failures[0])


class SnapshotPaths(unittest.TestCase):
    def test_the_snapshot_holds_every_file_the_builder_reads(self):
        """A file it lacks makes the wiki check report sections nobody changed."""
        opened, watching = set(), True

        def watch(event, args):  # an audit hook cannot be removed, so it is switched off
            if watching and event == "open" and isinstance(args[0], (str, os.PathLike)):
                path = Path(os.path.abspath(args[0]))
                if path.is_relative_to(ROOT):
                    opened.add(path.relative_to(ROOT).as_posix())

        sys.addaudithook(watch)
        try:
            content.build(ROOT, [])
        finally:
            watching = False
        self.assertIn("files/data/global/excel/uniqueitems.txt", opened)
        self.assertEqual([], sorted(path for path in opened
                                    if not any(path == held or path.startswith(held + "/") for held in snapshot.PATHS)))


class FixtureRoot(unittest.TestCase):
    def test_wiki_md_names_the_tables_the_fixture_root_lacks(self):
        excel = ROOT / "pd2rx/tests/fixtures/wiki/root/files/data/global/excel"
        text = " ".join((ROOT / "pd2rx/docs/wiki.md").read_text(encoding="utf-8").split())
        for table in ("cubemain", "uniqueitems", "setitems", "sets", "monstats", "charstats", "levels",
                      "magicprefix", "magicsuffix", "propertygroups"):
            self.assertFalse((excel / f"{table}.txt").exists(), table)
            self.assertIn(f"`{table}`", text)
        self.assertIn("a topic returns no pages there", text)


class PropertyText(unittest.TestCase):
    """The properties BRODIABLO/Diablo#2222 names, read from pd2rX's own tables."""

    @classmethod
    def setUpClass(cls):
        cls.properties = Properties(db.Generator(db.Tables(ROOT)))

    def says(self, expected, code, param="", low="", high=""):
        self.assertEqual(expected, self.properties.lines(code, param, low, high))

    def test_cold_and_poison_length_are_seconds(self):
        self.says(["Chill lasts 3 Seconds"], "cold-len", "", "75", "75")
        self.says(["Poison lasts [1-2] Seconds"], "pois-len", "", "25", "50")

    def test_sockets_with_and_without_values(self):
        self.says(["Socketed ([2-3])"], "sock", "", "2", "3")
        self.says(["Socketed (4)"], "sock", "4")
        self.says(["Socketed"], "sock")

    def test_charged_skill_with_negative_charges(self):
        self.says(["Level 1 Blink (60 Charges)"], "charged", "429", "60", "1")
        line, = self.properties.lines("charged", "Fire Ball", "-20", "-3")
        self.assertRegex(line, r"^Level \[\d+-\d+\] Fire Ball \(\[\d+-\d+\] Charges\)$")

    def test_durability_and_ethereal(self):
        self.says(["+20 to Maximum Durability"], "dur", "", "20", "20")
        self.says(["Ethereal (Cannot be Repaired)"], "ethereal", "", "1", "1")
        self.says(["Repairs 1 Durability in 4 Seconds"], "rep-dur", "25")
        self.says(["Repairs 1 Durability in 20 Seconds"], "rep-dur", "", "5", "5")

    def test_skill_properties(self):
        self.says(["+2 to a Random Sorceress Skill",
                   "12% Chance to Cast that Skill at Level [22-26] on Casting (8% when it has a Casting Delay)"],
                  "sorc-skill-rand-ctc", "2", "12", "26")
        self.says(["Your Ravens Deal +1250 Cold Damage"], "eaglehorn-raven", "", "1250", "1250")
        self.says(["Cold Arrow fires [3-4] additional arrows"], "extra-cold-arrows", "", "3", "4")
        self.says(["+[1-2] to Cold Skills"], "coldskill", "", "1", "2")

    def test_map_stats_name_what_they_change(self):
        self.says(["Monsters have [20-30]% Increased Maximum Life"], "map-mon-hp%", "", "20", "30")
        self.says(["Players have -[40-50]% Enhanced Defense"], "map-play-ac%", "", "-40", "-50")
        self.says(["Monster's Melee Attacks Deal Splash Damage"], "map-mon-splash", "430", "100", "1")

    def test_a_map_event_and_map_lengths_are_not_reanimates_or_per_level_stats(self):
        self.says(["Map contains a random event"], "map-force-event-l", "1", "63", "63")
        for code, what in (("map-mon-dmg-cold", "Chill"), ("map-mon-dmg-pois", "Poison")):
            line = self.properties.lines(code, "", "25", "50")[2]
            self.assertEqual(f"Monsters' {what} lasts [1-2] Seconds", line)
        self.assertEqual(set(), self.properties.unknown)

    def test_one_second_is_singular(self):
        self.says(["Chill lasts 1 Second"], "cold-len", "", "25", "25")
        self.says(["Repairs 1 Durability in 1 Second"], "rep-dur", "100")
        line, = self.properties.lines("dmg-pois", "25", "256", "256")
        self.assertEqual("+25 Poison Damage over 1 Second", line)

    def test_a_string_of_two_lines_is_two_lines(self):
        for code in ("map-glob-dropethereal", "map-glob-dropsocketed"):
            lines = self.properties.lines(code, "", "10", "20")
            self.assertEqual(2, len(lines), code)
            self.assertNotIn("\n", "".join(lines))

    def test_reanimate_above_monstats_id_410_names_the_right_monster(self):
        line, = self.properties.lines("reanimate", "411", "5", "5")
        self.assertEqual("5% Reanimate as: Charged Bolt Sentry", line)

    def test_property_groups_print_only_what_the_game_data_proves(self):
        self.assertEqual(3, len(self.properties.lines("eternity-update", "", "1", "1")))  # PickMode 0: all
        # PickMode 1 and 2 pick at random, and nothing says how many: left off and listed, never "One of"
        for group in ("Virulent-Affix1", "skilltab-war", "magdam-rand"):
            self.assertEqual([], self.properties.lines(group, "", "1", "1"), group)
        self.assertEqual({"virulent-affix1", "skilltab-war", "magdam-rand"}, self.properties.left_off)
        self.assertEqual(set(), self.properties.unknown)


class RecipeRowCorrections(unittest.TestCase):
    """A correction written as a table row ("|..." or "!...") shows on the recipe tables of both wikis."""

    def entry(self):
        found = {"name": "Gems", "tables": [{"title": "", "head": ["Ingredients", "Result"],
                                             "rows": [["1 Ring", "Amulet"], [["2 Gems", "1 Rune"], "Charm"]]}],
                 "corrections": [{"text": "|-\n|2 [[Gem|Gems]]||Charm", "why": "w1", "corrected": True},
                                 {"text": "| 3 Keys || Portal", "why": "w2", "corrected": True},
                                 {"text": "Prose.", "why": "w3", "corrected": True}]}
        recipes.row_corrections(found)
        return found

    def test_a_row_correction_marks_our_row_or_prints_its_cells(self):
        entry = self.entry()
        self.assertEqual(["Prose."], [c["text"] for c in entry["corrections"]])
        self.assertEqual({"1": "w1"}, entry["tables"][0]["fixed"])
        self.assertEqual([{"cells": ["3 Keys", "Portal"], "why": "w2"}], entry["fix_rows"])

    def test_the_website_shows_both(self):
        added = []
        page = mock.Mock(add=added.append)
        site_recipes.render(page, self.entry(), None)
        text = "".join(added)
        self.assertIn('<tr class="fix" title="w1"><td>2 Gems<br>1 Rune</td>', text)
        self.assertIn('<p class="fix" title="w2">3 Keys - Portal (corrected for pd2rX)</p>', text)
        self.assertNotIn("|", text)

    def test_the_game_shows_both_in_green(self):
        class Font:
            def fit(self, text, width, size):
                return size

            def wrap(self, text, width, size):
                return [text]

        column = game_recipes.page(Font(), {}, {"label": "R", "title": "R", "entries": [self.entry()]})[-1]
        green = [child["fields"]["text"] for child in column.children
                 if child["type"] == "TextBoxWidget" and child["fields"]["style"]["fontColor"] == pages.GREEN]
        self.assertTrue(any("2 Gems" in text and "1 Ring" not in text for text in green), green)
        self.assertIn("3 Keys - Portal", green)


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


class IconSheets(unittest.TestCase):
    """An entry can name its own icon sheet, so one topic shows pictures from several."""

    ENTRIES = [{"name": "Gale", "icon_frame": 1, "description": "wind", "required_level": 1, "rows": [],
                "synergies": []},
               {"name": "Ring", "description": "ring", "required_level": 1, "rows": [], "synergies": [],
                "icons": {"sprite": "data/hd/global/ui/items/ring.sprite", "frames": 1}}]

    def test_the_website_cuts_each_entrys_own_sheet(self):
        topic = {"id": "t", "title": "T", "kind": "skills", "icons": {"sprite": "skills.sprite", "frames": 2},
                 "pages": [{"id": "T", "title": "T", "label": "T", "wiki_page": None, "entries": self.ENTRIES}]}
        content = {"topics": [topic], "imported_text": {"menu": [], "license": "x", "license_url": "x", "sources": {
            title: {"url": "x", "revision": 1, "changed": "x"} for title in ("Main Page", "MediaWiki:Sidebar")}}}
        with tempfile.TemporaryDirectory() as root:
            for path, width in (("skills.sprite", 4), ("data/hd/global/ui/items/ring.sprite", 3)):
                sheet = Path(root) / path
                sheet.parent.mkdir(parents=True, exist_ok=True)
                sheet.write_bytes(b"SpA1" + struct.pack("<HH8I", 31, 1, width, 1, 0, 1, 0, 0, width * 4, 4)
                                  + bytes(width * 4))
            out = site.render(content, root)
        self.assertEqual({"img/t-1.png", "img/ring-0.png"}, {name for name in out if name.startswith("img/")})
        page = out["T.html"].decode("utf-8")
        self.assertIn("img/t-1.png", page)
        self.assertIn("img/ring-0.png", page)

    def test_the_game_draws_each_entrys_own_sheet(self):
        column = pages.skill_page(font.load(ROOT), {"entries": self.ENTRIES}, "Skills\\icons")
        drawn = [(child["fields"]["filename"], child["fields"]["frame"]) for child in column.children
                 if child["type"] == "ImageWidget" and "frame" in child["fields"]]
        self.assertEqual([("Skills\\icons", 1), ("items\\ring", 0)], drawn)


class FixedValues(unittest.TestCase):
    """A value that is the same at every level is a row of our own, shown without the wiki text."""

    def entry(self, **more):
        return {"name": "Golem", "icon_frame": 0, "description": "clay", "required_level": 6, "rows": [],
                "synergies": [], "fixed": [{"label": "Crushing Blow", "value": "25%"}], **more}

    def shown(self, entry):
        added = []
        page = mock.Mock(add=lambda *parts: added.extend(parts))
        site_skills.render(page, entry, "img/x.png")
        column = pages.skill_page(font.load(ROOT), {"entries": [entry]}, "icons")
        return "".join(added), "\n".join(c["fields"]["text"] for c in column.children if "text" in c["fields"])

    def test_both_wikis_show_it_without_imported_text(self):
        web, game = self.shown(self.entry())
        self.assertIn("<li><b>Crushing Blow:</b> 25%</li>", web)
        self.assertIn("Crushing Blow: 25%", game)

    def test_it_stands_in_for_the_wikis_line_of_the_same_label(self):
        web, game = self.shown(self.entry(imported={"facts": [{"label": "Crushing Blow", "value": "old"}]}))
        self.assertNotIn("old", web + game)

    def test_a_value_the_latest_release_lacks_is_marked(self):
        entry = self.entry(fixed=[{"label": "Crushing Blow", "value": "25%"}, {"label": "Radius", "value": "4"}])
        old = self.entry(fixed=[{"label": "Crushing Blow", "value": "20%"}, {"label": "Gone", "value": "1"}])

        def built(found):
            return {"topics": [{"id": "t", "pages": [{"id": "P", "entries": [found]}]}]}

        removed = release.mark(built(entry), built(old))
        web, _game = self.shown(entry)
        self.assertIn("next release, released: 20%", web)
        self.assertIn("next release, not in it", web)
        self.assertEqual(({}, ["Gone (row)"]), (removed, entry["released_only"]))


class Introductions(unittest.TestCase):
    """The in-game pages show a page's introduction, without the statements nobody has checked."""

    INTRO = [{"heading": "About", "blocks": [{"depth": 0, "text": "Said by us.", "checked": True, "corrected": False},
                                             {"depth": 1, "text": "Set right.", "checked": False, "corrected": True},
                                             {"depth": 0, "text": "Unproven.", "checked": False, "corrected": False}]},
             {"heading": "Empty", "blocks": []}]

    def test_every_kind_of_page_shows_it_above_its_entries(self):
        class Font:
            def fit(self, text, width, size):
                return size

            def wrap(self, text, width, size):
                return [text]

        found = {"label": "P", "title": "P", "entries": [], "imported_intro": self.INTRO}
        for name, column in (("skills", pages.skill_page(Font(), found, "icons")),
                             ("runewords", pages.runeword_page(Font(), found)),
                             ("recipes", game_recipes.page(Font(), {}, found)[-1])):
            shown = {c["fields"]["text"]: c["fields"]["style"]["fontColor"] for c in column.children
                     if "text" in c["fields"]}
            self.assertEqual(pages.WHITE, shown.get("Said by us."), name)
            self.assertEqual(pages.GREEN, shown.get("- Set right."), name)
            self.assertNotIn("Unproven.", "".join(shown), name)
            self.assertEqual(["About"], [mark for mark, _y in column.marks], name)
            self.assertNotIn("Empty", shown, name)


class MenuLabels(unittest.TestCase):
    """A long name in the side menu takes a second line, so it stays readable at 720p."""

    def test_no_label_shrinks_below_the_readable_size(self):
        face = font.load(ROOT)
        labels = [label for _title, entries in MENU for _target, label in entries] + [
            "Soul Shards and Beacon", "Appearance and Sound", "All Unique Non-Weapons"]
        for label in labels:
            text, size = pages.tab_label(face, pages.plain(label))
            lines = text.split("\n")
            self.assertGreaterEqual(size, 22, label)
            self.assertLessEqual(len(lines) * size * pages.PITCH, pages.TAB_HEIGHT, label)
            self.assertLessEqual(max(face.width(line, size) for line in lines), pages.TAB_WIDTH - 20, label)
            self.assertEqual(pages.plain(label), " ".join(lines))
        self.assertEqual(("Runewords", 30), pages.tab_label(face, "Runewords"))
        self.assertIn("\n", pages.tab_label(face, "Soul Shards and Beacon")[0])
