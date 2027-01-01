"""The website marks what differs from the latest release and names what it was built from (BRODIABLO/Diablo#2068)."""

import json
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import build_wiki  # noqa: E402
from wiki import release  # noqa: E402
from wiki.site import items, removed_note, runewords, tables  # noqa: E402
from wiki.site.page import Page  # noqa: E402

FIXTURES = ROOT / "pd2rx/tests/fixtures/wiki"
EXCEL = "files/data/global/excel"


def put(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")


def git(folder, *args):
    return subprocess.run(["git", "-C", str(folder), "-c", "user.name=t", "-c", "user.email=t@t",
                           "-c", "core.autocrlf=false", *args], check=True, capture_output=True, text=True).stdout.strip()


class Website(unittest.TestCase):
    """A sample checkout tagged v1 whose tables then change, and its website built with and without that release."""

    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        root, wiki = Path(temp.name) / "root", Path(temp.name) / "wiki"
        shutil.copytree(FIXTURES / "root/files", root / "files")
        sprite = root / "files/data/hd/global/ui/spells/druid/drskillicon.sprite"
        sprite.parent.mkdir(parents=True)
        sprite.write_bytes(b"SpA1" + struct.pack("<HH8I", 31, 1, 62, 1, 0, 62, 0, 0, 248, 4) + bytes(range(248)))
        git(root, "init", "-q")
        git(root, "add", "-A", "-f")
        git(root, "commit", "-q", "-m", "release")
        git(root, "tag", "v1")
        for table, old, new in (("skills", "\t1500\t75\t", "\t1750\t75\t"), ("runes", "\tstr\t5\t9", "\tstr\t6\t9")):
            path = root / EXCEL / f"{table}.txt"
            text = path.read_text(encoding="utf-8")
            assert old in text, table
            put(path, text.replace(old, new, 1))
        git(root, "commit", "-q", "-am", "change")
        cls.commit = git(root, "rev-parse", "HEAD")[:12]

        for name, folder in (("MediaWiki__Sidebar.wiki", "pages"), ("index.json", ".")):
            put(wiki / folder / name, (FIXTURES / name).read_text(encoding="utf-8"))
        for name in ("RWHelms", "RWChests", "RWShields", "RWQuivers", "RWWeapons", "Elemental_Skills"):
            sample = FIXTURES / f"{name}.wiki"
            put(wiki / "pages" / f"{name}.wiki", sample.read_text(encoding="utf-8") if sample.exists() else "")
        git(wiki, "init", "-q")
        git(wiki, "add", ".")
        git(wiki, "commit", "-q", "-m", "import")
        ours = Path(temp.name) / "ours"
        put(ours / "pin.txt", git(wiki, "rev-parse", "HEAD"))
        put(ours / "corrections" / "none.json", "[]")
        cls.sites = {}
        with mock.patch.object(build_wiki, "WIKI", ours):
            for tag in ("v1", "none"):
                out = Path(temp.name) / f"out-{tag}"
                build_wiki.main(["site", str(out), "--root", str(root), "--wiki", str(wiki), "--release", tag])
                cls.sites[tag] = {p.name: p.read_text(encoding="utf-8") for p in (out / "site").glob("*.html")}

    def test_a_changed_value_is_marked_and_shows_the_released_one(self):
        runewords = self.sites["v1"]["RWHelms.html"]
        self.assertIn('+[7-10] to Strength <span class="next">next release, released: +[6-10] to Strength</span>',
                      runewords)
        skills = self.sites["v1"]["Elemental_Skills.html"]
        self.assertIn('<th>Duration (seconds) <span class="next">next release</span></th>'
                      '<td>70 <span class="next">next release, released: 60</span></td>', skills)

    def test_a_value_the_release_shares_is_not_marked(self):
        self.assertNotIn('+2 to Mana <span class="next">', self.sites["v1"]["RWHelms.html"])
        self.assertNotIn("released: 30", self.sites["v1"]["Elemental_Skills.html"])

    def test_every_page_names_the_release_and_the_commit(self):
        for name, page in self.sites["v1"].items():
            with self.subTest(name):
                self.assertIn(f"Built from pd2rX commit {self.commit}; the latest release is v1", page)

    def test_without_a_release_pages_say_so_and_nothing_is_marked(self):
        for name, page in self.sites["none"].items():
            with self.subTest(name):
                self.assertIn(f"Built from pd2rX commit {self.commit}; pd2rX has no release yet", page)
                self.assertNotIn('class="next"', page)


class Marks(unittest.TestCase):
    """Entries, rows and lines only one side has."""

    def entry(self, name, **more):
        return {"name": name, "required_level": 1, **more}

    def built(self, *entries):
        return {"topics": [{"id": "t", "pages": [{"id": "P", "entries": list(entries)}]}]}

    def test_new_and_removed_things_are_named(self):
        now = self.built(self.entry("Kept", rows=[{"label": "Damage", "values": ["1"]}],
                                    synergies=[{"skill": "Gust", "effect": "+2%"}],
                                    variants=[{"types": ["Helm"], "excluded": [], "lines": [{"text": "+1 to Mana"}]}]),
                         self.entry("Fresh"))
        then = self.built(self.entry("Kept", required_level=5, rows=[{"label": "Radius", "values": ["2"]}],
                                     synergies=[{"skill": "Twister", "effect": "+3%"}],
                                     variants=[{"types": ["Helm"], "excluded": [],
                                                "lines": [{"text": "+2 to Life"}]}]),
                          self.entry("Gone"))
        self.assertEqual(release.mark(now, then), {"P": ["Gone"]})
        kept, fresh = now["topics"][0]["pages"][0]["entries"]
        self.assertTrue(fresh["released_new"])
        self.assertEqual(kept["released_facts"], {"required_level": 5})
        self.assertEqual(kept["released_only"], ["Radius (row)", "Twister: +3%"])
        self.assertEqual((kept["rows"][0]["released"], kept["synergies"][0]["released"]), (None, None))
        variant = kept["variants"][0]
        self.assertEqual((variant["lines"][0]["released"], variant["released_only"]), (None, ["+2 to Life"]))

    def test_two_bonuses_from_one_skill_are_compared_one_by_one(self):
        def engorge(*effects):
            return self.built(self.entry("Engorge", synergies=[{"skill": "Blood Oath", "effect": x} for x in effects]))

        def marks(now, then):
            release.mark(now, then)
            entry = now["topics"][0]["pages"][0]["entries"][0]
            return [x.get("released", "same") for x in entry["synergies"]], entry.get("released_only")

        defense, life = "+25 Defense per Level", "+5 Replenish Life per Level"
        self.assertEqual(marks(engorge(defense, life), engorge(defense, life)), (["same", "same"], None))
        self.assertEqual(marks(engorge(defense, life), engorge(life, "+10 Defense per Level")),
                         (["+10 Defense per Level", "same"], None))
        self.assertEqual(marks(engorge(life, defense), engorge(defense)), ([None, "same"], None))
        self.assertEqual(marks(engorge(life), engorge(defense, life)), (["same"], [f"Blood Oath: {defense}"]))

    def test_item_classes_that_became_one_show_what_each_had(self):
        def variant(kinds, mana):
            return {"types": kinds, "excluded": [], "lines": [{"text": f"+{mana} to Mana"}]}

        now = self.built(self.entry("Kept", sockets=2, runes=["El"], variants=[variant(["Sword", "Axe"], 1)]))
        release.mark(now, self.built(self.entry("Kept", sockets=2, runes=["El"],
                                                variants=[variant(["Sword"], 1), variant(["Axe"], 2)])))
        entry = now["topics"][0]["pages"][0]["entries"][0]
        page = Page("Weapon Runewords", ["RWWeapons"])
        runewords.render(page, entry, None)
        html = "".join(page.parts)
        self.assertIn('+1 to Mana <span class="next">next release, released: +2 to Mana on Axes</span>', html)
        self.assertIn('released: separate versions for Swords and Axes', html)

    def test_an_item_class_only_the_release_has_is_named_on_the_page(self):
        sword, axe = ({"types": [kind], "excluded": [], "lines": [{"text": "+1 to Mana"}]} for kind in ("Sword", "Axe"))
        now = self.built(self.entry("Kept", sockets=2, runes=["El", "Tir"], variants=[dict(sword)]))
        release.mark(now, self.built(self.entry("Kept", sockets=2, runes=["El", "Tir"], variants=[sword, axe])))
        entry = now["topics"][0]["pages"][0]["entries"][0]
        page = Page("Weapon Runewords", ["RWWeapons"])
        runewords.render(page, entry, None)
        self.assertIn('<p class="next">next release: the Axes version is removed.</p>', "".join(page.parts))


class ItemAndTableMarks(unittest.TestCase):
    """The unique, set and table pages (BRODIABLO/Diablo#2248)."""

    def built(self, *entries):
        return {"topics": [{"id": "t", "pages": [{"id": "P", "entries": list(entries)}]}]}

    def html(self, renderer, now, then):
        removed = release.mark(now, then)
        page = Page("P", ["P"])
        for entry in now["topics"][0]["pages"][0]["entries"]:
            renderer.render(page, entry, None)
        removed_note(page, {"id": "P"}, {"removed": removed})
        return "".join(page.parts)

    def item(self, name, *blocks):
        return {"name": name, "corrections": [], "blocks": list(blocks)}

    def box(self, title, level, *lines, bonuses=()):
        return {"title": title, "level": level, "meta": ["Ring", f"Required Level: {level}"], "lines": list(lines),
                "bonuses": list(bonuses)}

    def test_an_item_page_marks_changed_lines_and_new_and_removed_items(self):
        now = self.built(
            self.item("Kept", self.box("Kept", 9, "+2 to Mana", "+1 to Life", bonuses=["+5 to Energy (2 items)"]),
                      self.box("Added Piece", 1, "+1 to Mana")),
            self.item("Fresh", self.box("Fresh", 1, "+1 to Mana")))
        then = self.built(
            self.item("Kept", self.box("Kept", 7, "+3 to Mana", "Knockback", bonuses=["+4 to Energy (2 items)"]),
                      self.box("Lost Piece", 1, "+1 to Mana")),
            self.item("Gone", self.box("Gone", 1, "+1 to Mana")))
        html = self.html(items, now, then)
        for found in ('Required Level: 9 <span class="next">next release, released: Required Level: 7</span>',
                      '<li>+2 to Mana <span class="next">next release, released: +3 to Mana</span></li>',
                      '<li>+1 to Life <span class="next">next release, not in it</span></li>',
                      '+5 to Energy (2 items) <span class="next">next release, released: +4 to Energy (2 items)</span>',
                      '<p class="next">next release: &quot;Knockback&quot; is removed.</p>',
                      '<p class="next">next release: this item is new.</p>',
                      '<p class="next">next release: Lost Piece is removed.</p>',
                      '<p class="next">next release: Fresh is new.</p>',
                      '<p class="next">next release: Gone is removed.</p>'):
            with self.subTest(found):
                self.assertIn(found, html)

    def test_unchanged_items_of_one_name_are_not_marked(self):
        def built(*lines):
            return self.built(*(self.item("Twin", self.box("Twin", 1, line)) for line in lines))

        html = self.html(items, built("+1 to Mana", "+1 to Life"), built("+1 to Life", "+1 to Mana"))
        self.assertNotIn('class="next"', html)

    def rows(self, *found):
        entries = [{"name": cells[0], "group": "G", "row": list(cells), "corrections": []} for cells in found]
        entries[0].update(first=True, head=[["Name", 2], ["Level", 1]], notes=[])
        entries[-1]["last"] = True
        return self.built(*entries)

    def test_a_table_page_marks_changed_new_and_removed_rows(self):
        now = self.rows(("Sturdy", "Armor", "4"), ("Sturdy", "Belt", "9"), ("Fresh", "Ring", "1"))
        then = self.rows(("Sturdy", "Belt", "9"), ("Sturdy", "Armor", "3"), ("Gone", "Ring", "2"))
        html = self.html(tables, now, then)
        self.assertIn('<tr><td>Sturdy</td><td>Armor</td><td>4 <span class="next">next release, released: 3</span>'
                      '</td></tr><tr><td>Sturdy</td><td>Belt</td><td>9</td></tr>', html)
        self.assertIn('<td>Fresh <p class="next">next release: new.</p></td>', html)
        self.assertIn('<p class="next">next release: Gone | Ring | 2 is removed.</p>', html)

    def test_a_changed_first_cell_shows_the_released_one(self):
        def built(number):
            entries = [{"name": "El", "group": "Runes", "row": [number, "El"], "corrections": [], "first": True,
                        "last": True, "head": [["#", 1], ["Rune", 2]], "notes": []}]
            return self.built(*entries)

        self.assertIn('<tr><td>2 <span class="next">next release, released: 1</span></td><td>El</td></tr>',
                      self.html(tables, built("2"), built("1")))

    def test_a_removed_row_of_a_shared_name_says_which_one(self):
        html = self.html(tables, self.rows(("Sturdy", "Armor", "4")),
                         self.rows(("Sturdy", "Armor", "4"), ("Sturdy", "Belt", "9")))
        self.assertIn('next release: Sturdy | Belt | 9 is removed.', html)
        self.assertNotIn("<td>Sturdy <", html)

    def skin_marks(self, *notes):
        """The box after marking; the release, built without the wiki text, has the Alternate skin line."""
        now = self.item("Kept", self.box("Kept", 9, "+1 to Mana"))
        now["imported"] = {"notes": [{"text": text} for text in notes]}
        then = self.item("Kept", self.box("Kept", 9, "+1 to Mana"))
        then["blocks"][0]["meta"].append("May drop with an Alternate skin")
        self.assertEqual(release.mark(self.built(now), self.built(then)), {})
        return now["blocks"][0]

    def test_a_skin_line_the_wiki_notes_replace_is_no_difference(self):
        box = self.skin_marks("This item has a rare Alternate skin.")
        self.assertNotIn("released_only", box)
        self.assertNotIn("released", box)

    def test_a_skin_line_nothing_replaces_is_still_a_difference(self):
        self.assertEqual(self.skin_marks()["released_only"], ["May drop with an Alternate skin"])


class Latest(unittest.TestCase):
    def answer(self, code, out="", error=""):
        done = subprocess.CompletedProcess([], code, out, error)
        return mock.patch.object(release.subprocess, "run", return_value=done)

    def test_the_latest_release_is_its_tag_and_none_yet_is_none(self):
        with self.answer(0, "v1\n"):
            self.assertEqual(release.latest(), "v1")
        with self.answer(1, error="gh: Not Found (HTTP 404)"):
            self.assertIsNone(release.latest())

    def test_another_failure_is_not_taken_for_no_release(self):
        with self.answer(1, error="no network"), self.assertRaisesRegex(SystemExit, "no network"):
            release.latest()


class Offline(unittest.TestCase):
    def test_the_content_command_asks_github_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            with mock.patch.object(release, "latest", side_effect=AssertionError("asked")):
                build_wiki.main(["content", folder, "--root", str(FIXTURES / "root")])
            self.assertNotIn("built_from", json.loads((Path(folder) / "content.json").read_text(encoding="utf-8")))


if __name__ == "__main__":
    unittest.main()
