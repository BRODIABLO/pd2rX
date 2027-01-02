"""The wiki check of a pull request (BRODIABLO/Diablo#2068), replayed on a sample repository of its own."""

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
import check_wiki  # noqa: E402
import mark_wiki  # noqa: E402
from wiki import corrections, source  # noqa: E402
from wiki.game import art, font  # noqa: E402

FIXTURES = ROOT / "pd2rx/tests/fixtures/wiki"
SKILLS = "files/data/global/excel/skills.txt"
DESCS = "files/data/global/excel/skilldesc.txt"
RUNES = "files/data/global/excel/runes.txt"
# files of the sample repository only, so their paths are put together
RULE = "plugin/core-rules/" + "rule.cpp"
RULE_TEST = "plugin/tests/" + "rule_test.cpp"
NOTE = "docs/" + "note.md"


def git(folder, *args):
    return subprocess.run(["git", "-C", str(folder), "-c", "user.name=t", "-c", "user.email=t@t",
                           "-c", "core.autocrlf=false", *args], check=True, capture_output=True, text=True).stdout.strip()


def put(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")


class Replay(unittest.TestCase):
    """One base commit; each test commits its own change on it and runs the check."""

    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.repo, cls.wiki = Path(temp.name) / "repo", Path(temp.name) / "wiki"

        for name, folder in (("MediaWiki__Sidebar.wiki", "pages"), ("index.json", ".")):
            put(cls.wiki / folder / name, (FIXTURES / name).read_text(encoding="utf-8"))
        for name in ("RWHelms", "RWChests", "RWShields", "RWQuivers", "RWWeapons", "Elemental_Skills"):
            sample = FIXTURES / f"{name}.wiki"
            put(cls.wiki / "pages" / f"{name}.wiki", sample.read_text(encoding="utf-8") if sample.exists() else "")
        git(cls.wiki, "init", "-q")
        git(cls.wiki, "add", ".")
        git(cls.wiki, "commit", "-q", "-m", "import")

        shutil.copytree(ROOT / "pd2rx/tools", cls.repo / "pd2rx/tools", ignore=shutil.ignore_patterns("__pycache__"))
        shutil.copytree(FIXTURES / "root/files", cls.repo / "files")
        # The missing-group tests need a group of their own: a real one goes when its pages land.
        groups = cls.repo / check_wiki.NOT_COVERED
        (groups / "warlock-skills.toml").unlink(missing_ok=True)
        put(groups / "test-group.toml", 'ticket = 1\ntitle = "Test skills"\ncovers = ["skill:war"]\n')
        for real in (font.FONT, art.BACKGROUND):
            (cls.repo / real).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / real, cls.repo / real)
        sprite = cls.repo / "files/data/hd/global/ui/spells/druid/drskillicon.sprite"
        sprite.parent.mkdir(parents=True)
        sprite.write_bytes(b"SpA1" + struct.pack("<HH8I", 31, 1, 62, 1, 0, 62, 0, 0, 248, 4) + bytes(range(248)))
        text = (FIXTURES / "Elemental_Skills.wiki").read_text(encoding="utf-8")
        cls.entry = {"page": "Elemental Skills", "section": "Hurricane", "find": "lasts a while",
                     "wiki_sha": corrections.fingerprint(source.sections(text, 2)["Hurricane"]),
                     "text": "lasts 60 seconds", "why": "The skill table says so."}
        put(cls.repo / "pd2rx/wiki/corrections/druid-elemental.json", json.dumps([cls.entry]))
        put(cls.repo / "pd2rx/wiki/pin.txt", git(cls.wiki, "rev-parse", "HEAD") + "\n")
        put(cls.repo / "pd2rx/customizations.toml", 'upstream = "a"\n')
        put(cls.repo / RULE, "// rule\n")
        git(cls.repo, "init", "-q")
        git(cls.repo, "add", "-A", "-f")
        git(cls.repo, "commit", "-q", "-m", "base")
        cls.base = git(cls.repo, "rev-parse", "HEAD")
        for commit in ("a", "b"):  # the PD2R commits the register names, which the marks are read against
            git(cls.repo, "tag", commit)

    def setUp(self):
        git(self.repo, "reset", "-q", "--hard", self.base)
        git(self.repo, "clean", "-qfd")

    def edit(self, path, old, new):
        text = (self.repo / path).read_text(encoding="utf-8")
        self.assertIn(old, text)
        put(self.repo / path, text.replace(old, new, 1))

    def add_line(self, path, line):
        put(self.repo / path, (self.repo / path).read_text(encoding="utf-8").rstrip("\n") + "\n" + line + "\n")

    def check(self, message="change", wiki=True):
        git(self.repo, "add", "-A")
        git(self.repo, "commit", "-q", "--allow-empty", "-m", message)
        code, lines = check_wiki.run(self.repo, self.base, self.wiki if wiki else None)
        return code, "\n".join(lines)

    def longer_hurricane(self):
        self.edit(SKILLS, "\t1500\t75\t", "\t1750\t75\t")

    def test_a_number_that_changes_under_explanations_needs_wiki_text_or_a_reason(self):
        self.longer_hurricane()
        code, said = self.check()
        self.assertEqual(code, 1, said)
        self.assertIn("Druid - Elemental Skills / Elemental Skills / Hurricane: numbers (has explanations)", said)
        self.assertIn("Wiki: none - <reason>", said)
        code, said = self.check("note\n\nWiki: none - the text gives no duration")
        self.assertEqual(code, 0, said)

    def test_the_wiki_text_in_the_same_pull_request_passes(self):
        self.longer_hurricane()
        self.edit("pd2rx/wiki/corrections/druid-elemental.json", "lasts 60 seconds", "lasts 70 seconds")
        code, said = self.check()
        self.assertEqual(code, 0, said)
        self.assertIn("wiki text: changed (pd2rx/wiki/corrections/druid-elemental.json)", said)

    def test_a_number_without_explanations_updates_by_itself_and_no_wiki_text_is_said(self):
        self.edit(RUNES, "\tstr\t5\t9", "\tstr\t6\t9")
        code, said = self.check(wiki=False)
        self.assertEqual(code, 0, said)
        self.assertIn("ran without the wiki text", said)
        self.assertIn("Runewords / RWHelms / Sample: numbers", said)

    def test_a_new_skill_on_a_built_page_passes(self):
        self.add_line(SKILLS, "Gale\t251\tdru\tgale\t30\t8\tcold\t25\t50\t4\t4\t30\t0\t0\t8\t1500\t75\t13")
        self.add_line(DESCS, "gale\t1\t5\tGaleName\tGaleLong\t\t\t\t")
        code, said = self.check()
        self.assertEqual(code, 0, said)
        self.assertIn("Elemental Skills / Gale: new", said)
        self.assertNotIn("not covered yet", said)

    def warlock_skill(self):
        self.add_line(SKILLS, "Volley\t6\twar\tvolley\t1\t8\t\t\t\t\t\t\t\t\t\t\t\t")
        self.add_line(DESCS, "volley\t1\t1\tVolleyName\tVolleyLong\t\t\t\t")

    def test_a_new_skill_of_a_missing_page_group_is_not_covered_yet(self):
        self.warlock_skill()
        code, said = self.check()
        self.assertEqual(code, 0, said)
        self.assertIn("not covered yet (BRODIABLO/Diablo#1): new skill:war 'Volley'", said)

    def test_a_new_skill_with_no_page_and_no_missing_group_fails(self):
        self.edit("pd2rx/tools/wiki/not_covered/test-group.toml", '"skill:war"', "")
        self.warlock_skill()
        code, said = self.check("add Volley\n\nWiki: none - no reason excuses a missing page")
        self.assertEqual(code, 1, said)
        self.assertIn("new skill:war 'Volley' has no wiki page", said)

    def test_player_facing_plugin_code_needs_the_wiki_line_or_wiki_text(self):
        self.edit(RULE, "rule", "another rule")
        code, said = self.check("fix\n\nChangelog: none")
        self.assertEqual(code, 1, said)
        self.assertIn(f"plugin code changed: {RULE}", said)
        code, said = self.check("again\n\nWiki: none")
        self.assertEqual(code, 1, "a line without a reason does not count: " + said)
        code, said = self.check("note\n\nWiki: none - refactor, same behaviour")
        self.assertEqual(code, 0, said)

    def test_an_inline_implementation_file_is_plugin_code(self):
        put(self.repo / ("plugin/core-ui/" + "stock.inl"), "// native\n")
        code, said = self.check()
        self.assertEqual(code, 1, said)
        self.assertIn("plugin code changed", said)

    def test_a_shipped_plugin_dll_or_patch_needs_the_wiki_line_or_wiki_text(self):
        for path in ("plugin/stash-page-grid/" + "stash-page-grid.dll",
                     "plugin/auto-pickup/patches/" + "1-change.patch"):
            with self.subTest(path=path):
                self.setUp()
                put(self.repo / path, "shipped\n")
                code, said = self.check()
                self.assertEqual(code, 1, said)
                self.assertIn(f"plugin code changed: {path}", said)
                code, said = self.check("note\n\nWiki: none - rebuild, same behaviour")
                self.assertEqual(code, 0, said)

    def test_a_dll_of_tests_or_tools_is_not_shipped(self):
        for path in ("plugin/tests/" + "probe.dll", "plugin/horror-night/tools/" + "probe.dll", "tools/" + "probe.dll"):
            with self.subTest(path=path):
                self.assertFalse(check_wiki.plugin_code(path))

    def test_a_tests_only_change_passes_without_a_build(self):
        put(self.repo / RULE_TEST, "// test\n")
        put(self.repo / "pd2rx/tests/test_new.py", "# test\n")
        put(self.repo / NOTE, "note\n")
        with mock.patch.object(check_wiki, "build_head", side_effect=AssertionError("built")):
            code, said = self.check()
        self.assertEqual(code, 0, said)

    def test_a_wiki_that_does_not_build_fails(self):
        (self.repo / "files/data/global/excel/gems.txt").unlink()
        code, said = self.check()
        self.assertEqual(code, 1, said)
        self.assertIn("the wiki does not build", said)

    def test_a_page_over_its_budget_fails(self):
        self.longer_hurricane()
        with mock.patch.object(check_wiki.game, "LIMIT", 1):
            code, said = self.check("note\n\nWiki: none - text gives no duration")
        self.assertEqual(code, 1, said)
        self.assertIn("over 1 widgets", said)

    def test_a_sync_merged_into_the_target_after_the_branch_left_it_is_no_sync(self):
        self.edit("pd2rx/customizations.toml", '"a"', '"b"')
        git(self.repo, "commit", "-q", "-am", "sync on the target")
        target = git(self.repo, "rev-parse", "HEAD")
        git(self.repo, "reset", "-q", "--hard", self.base)
        self.edit(RULE, "rule", "another rule")
        git(self.repo, "commit", "-q", "-am", "fix")
        code, lines = check_wiki.run(self.repo, target, self.wiki)
        self.assertEqual(code, 1, lines)

    def test_a_sync_is_not_held_up_by_text_but_is_by_a_broken_build(self):
        self.edit("pd2rx/customizations.toml", '"a"', '"b"')
        self.longer_hurricane()
        code, said = self.check()  # resolved by hand: nothing marked the section
        self.assertEqual(code, 1, said)
        self.assertIn('lack the "explanation being checked" mark: Elemental Skills / Hurricane', said)
        self.assertIn(f"mark_wiki.py --base {self.base}", said)
        stale = '[{"page": "Elemental Skills", "section": "Hurricane", "text": "0", "upstream": "a"}]'
        put(self.repo / "pd2rx/wiki/checking.json", stale)  # its text was edited since: no wiki shows it
        self.assertEqual(self.check()[0], 1)
        with mock.patch.object(mark_wiki, "REPO", self.repo):
            self.assertEqual(mark_wiki.main(["--base", self.base]), 0)
        self.assertIn('"section": "Hurricane"', (self.repo / "pd2rx/wiki/checking.json").read_text(encoding="utf-8"))
        code, said = self.check()
        self.assertEqual(code, 0, said)
        self.assertIn("PD2R sync, not blocking", said)
        self.assertIn("Hurricane", said)
        (self.repo / "files/data/global/excel/gems.txt").unlink()
        self.assertEqual(self.check()[0], 1)


class PagedRecipes(unittest.TestCase):
    def test_a_recipe_that_a_page_entry_covers_has_a_page_and_another_has_none(self):
        # BRODIABLO/Diablo#2181: the Cube pages group many recipes under one entry name.
        entry = {"name": "Equipment Corruptions", "covers": ["weapon -> destroyed (ethereal rare) (25%)"]}
        built = {"topics": [{"title": "Cube", "pages": [{"id": "corruptions", "entries": [entry]}]}]}
        new = {("recipe", name): name for name in ("Weapon -> Destroyed (ethereal rare) (25%)", "no such recipe")}
        failures, notes = check_wiki.uncovered(ROOT, built, new)
        self.assertEqual(len(failures), 1, failures)
        self.assertIn("new recipe 'no such recipe' has no wiki page", failures[0])
        self.assertEqual(notes, [])


class BrokenLinks(unittest.TestCase):
    def test_a_missing_page_anchor_or_picture_is_named(self):
        files = {"a.html": b'<h2 id="x">X</h2><a href="#x">1</a><a href="#y">2</a><a href="b.html">3</a>'
                           b'<a href="https://example.org/">4</a><img src="img/no.png">',
                 "search.js": b'const INDEX = [["A", "a.html#x"], ["B", "a.html#z"]];\n'}
        self.assertEqual(check_wiki.broken_site_links(files),
                         ["a.html: #y", "a.html: b.html", "search.js: a.html#z", "a.html: img/no.png"])

    def test_a_button_to_a_missing_panel_is_named(self):
        with tempfile.TemporaryDirectory() as folder:
            put(Path(folder) / "onehd.json", '"PanelManager:OpenPanel:pd2rx-wiki/One"\n'
                                             '"PanelManager:OpenPanel:pd2rx-wiki/Two"')
            self.assertEqual(check_wiki.broken_panel_links(Path(folder)), ["onehd.json: Two"])

    def panels(self, target):
        """The broken links of a page whose button opens `target`; page Two holds the widget S1."""
        with tempfile.TemporaryDirectory() as folder:
            put(Path(folder) / "onehd.json", json.dumps({"message": f"PanelManager:OpenPanel:pd2rx-wiki/{target}"}))
            put(Path(folder) / "twohd.json", json.dumps({"children": [{"name": "Body", "children": [{"name": "S1"}]}]}))
            return check_wiki.broken_panel_links(Path(folder))

    def test_a_button_to_a_section_the_page_holds_is_good(self):
        self.assertEqual(self.panels("Two/1"), [])

    def test_a_button_to_a_section_of_a_missing_page_is_named(self):
        self.assertEqual(self.panels("Three/1"), ["onehd.json: Three/1"])

    def test_a_button_to_a_missing_section_is_named(self):
        self.assertEqual(self.panels("Two/2"), ["onehd.json: Two/2"])


if __name__ == "__main__":
    unittest.main()
