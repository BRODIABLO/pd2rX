"""Tests for pd2rx/tools/check_changelog.py on a throwaway git repo. Run: python -m unittest discover -s pd2rx/tests"""

import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import git_fixture

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import check_changelog as cl  # noqa: E402

RUNES = "files/data/global/excel/runes.txt"
OTHER = "files/data/global/excel/misc.txt"
REGISTER = """upstream = "v1"

[[change]]
id = "zod-level"
kind = "row"
file = "files/data/global/excel/runes.txt"
key = { Name = "r33" }
cells = { level = "50" }
"""
FRAGMENT = "pd2rx/changelog.d/866-zod-level.md"


class CheckChangelog(unittest.TestCase):
    def setUp(self):
        git_fixture.isolate_tool(self, cl)
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        home = Path(self.tmp.name)
        git_fixture.seeded("check_changelog", self.start, home)
        self.repo = home

    def start(self, folder):
        self.repo = folder
        self.git("init", "-q", "-b", "main")
        self.git("config", "user.email", "t@t")
        self.git("config", "user.name", "t")
        self.write(RUNES, "Name\tlevel\r\nr33\t69\r\n")
        self.write(OTHER, "Name\tlevel\r\nx\t1\r\n")
        self.write("pd2rx/customizations.toml", REGISTER)
        self.write("pd2rx/changelog.d/README.md", "# format\n")
        self.commit("base")
        self.git("branch", "base")
        self.git("switch", "-q", "-c", "pr")

    def git(self, *args):
        git_fixture.run(["git", "-C", str(self.repo), *args], check=True, capture_output=True)

    def write(self, path, text):
        (self.repo / path).parent.mkdir(parents=True, exist_ok=True)
        (self.repo / path).write_bytes(text.encode())

    def commit(self, message="pr"):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", message)

    def check(self):
        return cl.run(self.repo, "base")

    def test_registered_file_without_fragment_fails(self):
        self.write(RUNES, "Name\tlevel\r\nr33\t50\r\n")
        self.commit()
        code, lines = self.check()
        self.assertEqual(code, 1)
        self.assertIn(RUNES, lines[0])

    def test_registered_file_with_fragment_passes(self):
        self.write(RUNES, "Name\tlevel\r\nr33\t50\r\n")
        self.write(FRAGMENT, "- Zod needs character level 50.\n")
        self.commit()
        self.assertEqual(self.check()[0], 0)

    def test_pd2rx_code_without_fragment_fails(self):
        self.write("pd2rx/plugins/thing/thing.cpp", "int x;\n")
        self.commit()
        self.assertEqual(self.check()[0], 1)

    def test_pd2rx_code_with_fragment_passes(self):
        self.write("pd2rx/plugins/thing/thing.cpp", "int x;\n")
        self.write(FRAGMENT, "#### Skills\n\n- A thing works.\n")
        self.commit()
        self.assertEqual(self.check()[0], 0)

    def test_docs_tools_tests_hooks_ci_and_register_are_exempt(self):
        self.write("pd2rx/README.md", "docs\n")
        self.write("pd2rx/tools/new_tool.py", "x = 1\n")
        self.write("pd2rx/tests/test_new.py", "x = 1\n")
        self.write("pd2rx/hooks/pre-push", "#!/bin/sh\n")
        self.write("pd2rx/customizations.toml", REGISTER + "\n# a comment\n")
        self.write("pd2rx/identities.toml", "reserve = 16\n")
        self.write(".github/workflows/pd2rx-ci.yml", "name: x\n")
        self.write("docs/README.md", "x\n")
        self.commit()
        self.assertEqual(self.check()[0], 0)

    def test_register_entry_files_are_exempt(self):
        self.write("pd2rx/customizations.toml", 'upstream = "v1"\n')
        self.write("pd2rx/customizations/zod-level.toml", REGISTER.replace('upstream = "v1"\n', ""))
        self.commit()
        code, lines = self.check()
        self.assertEqual(code, 0, lines)

    def test_entry_in_a_topic_file_registers_its_file(self):
        self.write("pd2rx/customizations.toml", 'upstream = "v1"\n')
        self.write("pd2rx/customizations/zod-level.toml", REGISTER.replace('upstream = "v1"\n', ""))
        self.commit("split register")
        self.git("branch", "-f", "base")
        self.write(RUNES, "Name\tlevel\r\nr33\t50\r\n")
        self.commit()
        code, lines = self.check()
        self.assertEqual(code, 1, lines)
        self.assertIn(RUNES, lines[0])

    def test_registered_ci_tool_and_doc_files_are_exempt(self):
        extra = ('\n[[change]]\nid = "ci"\nkind = "file"\nfile = ".github/workflows/pd2rx-ci.yml"\n'
                 'contains = ["x"]\n\n[[change]]\nid = "t"\nkind = "file"\nfile = "tools/tests/test_layout.py"\n'
                 'contains = ["x"]\n')
        self.write("pd2rx/customizations.toml", REGISTER + extra)
        self.write(".github/workflows/pd2rx-ci.yml", "x\n")
        self.write("tools/tests/test_layout.py", "x\n")
        self.commit("register")
        self.git("branch", "-f", "base")
        self.write(".github/workflows/pd2rx-ci.yml", "x2\n")
        self.write("tools/tests/test_layout.py", "x2\n")
        self.write(".github/workflows/pd2rx-ci.yml", "new\n")
        self.commit()
        self.assertEqual(self.check()[0], 0)

    def test_removing_a_customization_needs_a_fragment(self):
        self.write(RUNES, "Name\tlevel\r\nr33\t50\r\n")
        self.commit("customize")
        self.git("branch", "-f", "base")
        self.write(RUNES, "Name\tlevel\r\nr33\t69\r\n")  # PD2R's file restored
        self.write("pd2rx/customizations.toml", 'upstream = "v1"\n')  # entry deleted
        self.commit()
        code, lines = self.check()
        self.assertEqual(code, 1, lines)
        self.write(FRAGMENT, "- Zod is back to level 69.\n")
        self.commit()
        self.assertEqual(self.check()[0], 0)

    def test_unregistered_pd2r_file_is_left_to_the_register_check(self):
        self.write(OTHER, "Name\tlevel\r\nx\t2\r\n")
        self.commit()
        self.assertEqual(self.check()[0], 0)

    def test_pd2r_sync_is_exempt(self):
        self.write(RUNES, "Name\tlevel\r\nr33\t70\r\n")
        self.write("pd2rx/customizations.toml", REGISTER.replace('"v1"', '"v2"'))
        self.commit()
        self.assertEqual(self.check()[0], 0)

    def test_changelog_none_trailer_is_exempt(self):
        self.write("pd2rx/plugins/thing/thing.cpp", "int x;\n")
        self.commit("refactor: renumber\n\nChangelog: none\n")
        code, lines = self.check()
        self.assertEqual(code, 0)
        self.assertIn("Changelog: none", lines[0])

    def test_changelog_none_outside_a_trailer_line_does_not_exempt(self):
        self.write("pd2rx/plugins/thing/thing.cpp", "int x;\n")
        self.commit("refactor: say Changelog: none inline\n")
        self.assertEqual(self.check()[0], 1)

    def test_changelog_none_in_the_base_does_not_exempt(self):
        self.git("switch", "-q", "base")
        self.git("commit", "-q", "--allow-empty", "-m", "old\n\nChangelog: none\n")
        self.git("switch", "-q", "pr")
        self.git("rebase", "-q", "base")
        self.write("pd2rx/plugins/thing/thing.cpp", "int x;\n")
        self.commit()
        self.assertEqual(self.check()[0], 1)

    def test_existing_fragment_is_not_new(self):
        self.git("checkout", "-q", "base")
        self.write(FRAGMENT, "- Old entry.\n")
        self.commit("old fragment")
        self.git("switch", "-q", "pr")
        self.git("rebase", "-q", "base")
        self.write(RUNES, "Name\tlevel\r\nr33\t50\r\n")
        self.commit()
        self.assertEqual(self.check()[0], 1)

    def test_readme_is_not_a_fragment(self):
        self.write(RUNES, "Name\tlevel\r\nr33\t50\r\n")
        self.write("pd2rx/changelog.d/README.md", "# changed\n")
        self.commit()
        self.assertEqual(self.check()[0], 1)

    def test_badly_named_fragment_fails(self):
        self.write(RUNES, "Name\tlevel\r\nr33\t50\r\n")
        self.write("pd2rx/changelog.d/Zod Level.md", "- Zod needs level 50.\n")
        self.commit()
        self.assertEqual(self.check()[0], 1)

    def test_fragment_without_a_bullet_fails(self):
        self.write(RUNES, "Name\tlevel\r\nr33\t50\r\n")
        self.write(FRAGMENT, "\n")
        self.commit()
        self.assertEqual(self.check()[0], 1)

    def test_fragment_the_fold_would_reject_fails(self):
        for text in ("### Bug Fixes\n\n- x\n", "- x\nstray prose\n"):
            self.write(RUNES, "Name\tlevel\r\nr33\t50\r\n")
            self.write(FRAGMENT, text)
            self.commit()
            code, lines = self.check()
            self.assertEqual(code, 1, text)
            self.assertIn("expected", lines[0])

    def test_main_without_base_passes(self):
        with mock.patch.dict(os.environ):  # CI pull requests set GITHUB_BASE_REF
            os.environ.pop("GITHUB_BASE_REF", None)
            self.assertEqual(cl.main(["--repo", str(self.repo)]), 0)


if __name__ == "__main__":
    unittest.main()
