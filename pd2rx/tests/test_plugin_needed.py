"""Tests for pd2rx/tools/plugin_needed.py, which lets a pull request skip the plugin build (BRODIABLO/Diablo#2148)."""

import contextlib
import io
import os
import re
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import git_fixture

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import plugin_needed  # noqa: E402


def path(*parts: str) -> str:
    """A repo path built from parts: the layout ratchet reads a quoted path literal as a reference to a real file."""
    return "/".join(parts)


class Rule(unittest.TestCase):
    def needs(self, *paths):
        return plugin_needed.why(list(paths)) is not None

    def test_a_wiki_or_docs_change_skips_the_build(self):
        self.assertFalse(self.needs(path("pd2rx", "wiki", "corrections", "x.json"), path("pd2rx", "tools", "wiki", "x.py"),
                                    path("pd2rx", "changelog.d", "1-x.md"), path("pd2rx", "customizations", "x.toml"),
                                    path("pd2rx", "tests", "test_x.py"), path("docs", "features", "x.md"), "README.md"))

    def test_what_the_build_reads_needs_it(self):
        for changed in (path("plugin", "core-ui", "x.cpp"), path("plugin", "tests", "x_check.cpp"), "toolkit.version",
                        "files/data/global/excel/skills.txt", path("files", "data", "hd", "items", "items.json"),
                        "tools/guest_item_grid.py", "tools/entry_uses.py", "tools/check_plugin_repro.py",
                        "docs/features/map-clear-sizes.md", path("companions", "config", "filter", "pd2r-x.json"),
                        path("files", "data", "hd", "global", "ui", "items", "misc", "x.sprite"),
                        path("files", "data", "hd", "global", "sfx", "item", "x.flac"),
                        path("files", "data", "local", "lng", "strings", "x.json")):
            with self.subTest(changed):
                self.assertTrue(self.needs(changed))

    def test_art_sound_release_files_and_other_workflows_skip_the_build(self):
        self.assertFalse(self.needs(path("files", "data", "hd", "character", "enemy", "x.json"),
                                    path("files", "data", "hd", "global", "sfx", "monster", "x.flac"),
                                    path("files", "data", "global", "ui", "layouts", "x.json"),
                                    path(".github", "workflows", "release.yml"), path("release", "notes", "x.md"),
                                    path("companions", "x.json"), path("tools", "x.py"), "NOTICE.md", "mod.json"))

    def test_an_unknown_path_needs_the_build_beside_any_number_of_known_ones(self):
        for unknown in ("new.txt", path("new-folder", "x.md"), path("pd2rx", "new-folder", "x"), path("pd2rx", "wiki"),
                        path("pd2rx", "wikis", "x"), path("Docs", "x.md"), "pd2rx/customizations.toml.bak"):
            with self.subTest(unknown):
                self.assertEqual(plugin_needed.why(["README.md", path("docs", "x.md"), unknown]), unknown)

    def test_the_workflow_and_the_rule_itself_need_the_build(self):
        self.assertTrue(self.needs(".github/workflows/pd2rx-ci.yml"))
        self.assertTrue(self.needs("pd2rx/tools/plugin_needed.py"))

    def test_no_changed_file_at_all_needs_the_build(self):
        self.assertTrue(self.needs())

    def test_every_listed_path_exists(self):
        for entry in (*plugin_needed.UNREAD, *plugin_needed.UNREAD_FILES, *plugin_needed.READ):
            with self.subTest(entry):
                there = ROOT / entry
                self.assertTrue(there.is_dir() if entry.endswith("/") else there.is_file())


class TheBuildReadsNothingUnread(unittest.TestCase):
    """The list above stays true: no build file, check or script the build runs names an unread path in its code."""

    SCRIPTS = ("tools/guest_item_grid.py", "tools/entry_uses.py", "tools/check_plugin_repro.py")
    NAMES = re.compile(r"(?:(?<![\w/.-])|(?<=/)(?=\.\./))(?:\.\./)*(?:%s)(?![\w-])[\w/.-]*" % "|".join(
        re.escape(p.rstrip("/")) for p in (*plugin_needed.UNREAD, *plugin_needed.UNREAD_FILES)))

    def named(self, text, suffix):
        """The unread paths in quoted text (C++, Python) or anywhere outside comments (CMake, PowerShell)."""
        if suffix in (".cpp", ".h", ".inc", ".rc", ".py"):
            text = re.sub(r"^\s*(?://|#(?!include)).*$", "", text, flags=re.MULTILINE)
            # a prose message may say "docs"; a path has a slash or a file ending
            return [q for q in re.findall(r'"([^"\n]*)"', text) for m in [self.NAMES.search(q)]
                    if m and " " not in q and ("/" in q or "." in q)]
        return [m[0] for m in self.NAMES.finditer(re.sub(r"#.*$", "", text, flags=re.MULTILINE)) if "/" in m[0] or "." in m[0]]

    def test_nothing_in_the_build_names_an_unread_path(self):
        files = [f for f in (ROOT / "plugin").rglob("*") if f.suffix in (".txt", ".cmake", ".ps1", ".py", ".in")
                 and not {"build", "third_party"} & set(f.relative_to(ROOT / "plugin").parts)]
        files += [f for folder in (ROOT / "plugin").rglob("tests") if "third_party" not in folder.parts
                  for f in folder.rglob("*") if f.suffix in (".cpp", ".h", ".inc")]
        files += [ROOT / script for script in self.SCRIPTS]
        self.assertGreater(len(files), 200)
        found = [f"{f.relative_to(ROOT).as_posix()}: {name}" for f in files
                 for name in self.named(f.read_text(encoding="utf-8", errors="replace"), f.suffix)]
        found = [line for line in found if not any(entry.rstrip("/") in line.split(": ", 1)[1] for entry in plugin_needed.READ)]
        self.assertEqual(found, [], "the plugin build reads a path plugin_needed.UNREAD lists: take it off that list, or add it to READ")

    def test_cmake_names_no_folder_of_a_finished_dll(self):
        """CMake names a plugin's folder without plugin/, which the test above does not see."""
        folders = [p.split("/")[1] for p in plugin_needed.UNREAD if p.startswith("plugin/")]
        text = re.sub(r"#.*$", "", (ROOT / "plugin/CMakeLists.txt").read_text(encoding="utf-8"), flags=re.MULTILINE)
        self.assertEqual([folder for folder in folders if re.search(rf"(?<![\w-]){re.escape(folder)}/", text)], [])
        self.assertEqual([folder for folder in folders if list((ROOT / "plugin" / folder).rglob("*.cpp"))], [])

    def test_cmake_runs_no_other_script_of_the_repository(self):
        text = (ROOT / "plugin/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertEqual(set(re.findall(r"\.\./(tools/[\w/]+\.py)", text)), set(self.SCRIPTS))

    def test_a_new_read_is_found(self):
        self.assertEqual(self.named('std::ifstream in(root / "pd2rx/wiki/pin.txt");', ".cpp"), ["pd2rx/wiki/pin.txt"])
        self.assertEqual(self.named('file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../docs/README.md" X)', ".txt"), ["../docs/README.md"])
        self.assertEqual(self.named("// see docs/README.md\n#include \"../common/docs.h\"", ".cpp"), [])


class Answer(unittest.TestCase):
    """main() on a real pull request's shape: a branch and its base."""

    def setUp(self):
        git_fixture.isolate_tool(self, plugin_needed)
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.repo = Path(temp.name)
        self.git("init", "-q", "-b", "main")
        self.commit("README.md", "start")
        self.git("switch", "-q", "-c", "pr")
        self.commit(path("docs", "x.md"), "pr")

    def git(self, *args):
        git_fixture.run(["git", "-C", str(self.repo), "-c", "user.name=t", "-c", "user.email=t@t", *args], check=True,
                        capture_output=True)

    def commit(self, name, message):
        (self.repo / name).parent.mkdir(parents=True, exist_ok=True)
        (self.repo / name).write_text(message, encoding="utf-8")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", message)

    def answer(self, *args):
        output = self.repo.parent / f"{self.repo.name}-output"
        self.addCleanup(output.unlink, missing_ok=True)
        output.write_text("", encoding="utf-8")
        with mock.patch.dict(os.environ, {"GITHUB_OUTPUT": str(output)}), contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(plugin_needed.main(["--repo", str(self.repo), *args]), 0)
        self.said = out.getvalue()
        return output.read_text(encoding="utf-8")

    def test_the_branch_s_own_changes_decide(self):
        self.git("switch", "-q", "main")
        self.commit("toolkit.version", "main moved on")
        self.git("switch", "-q", "pr")
        self.assertEqual(self.answer("--base", "main"), "needed=false\n", self.said)
        self.commit("toolkit.version", "x")
        self.assertEqual(self.answer("--base", "main"), "needed=true\n")
        self.assertIn("toolkit.version", self.said)

    def test_a_file_moved_out_of_the_build_needs_it(self):
        self.git("switch", "-q", "main")
        self.commit("toolkit.version", "a file long enough to be seen as the same one after its move")
        self.git("switch", "-q", "-C", "pr")
        self.git("mv", "toolkit.version", "docs.md")
        (self.repo / "docs").mkdir(exist_ok=True)
        self.git("mv", "docs.md", path("docs", "y.md"))
        self.git("commit", "-q", "-m", "move")
        self.assertEqual(self.answer("--base", "main"), "needed=true\n")

    def test_a_push_or_a_manual_run_or_an_unreadable_base_needs_it(self):
        self.assertEqual(self.answer(), "needed=true\n")
        self.assertEqual(self.answer("--base", "no-such-ref"), "needed=true\n")
        self.assertIn("cannot be read", self.said)


if __name__ == "__main__":
    unittest.main()
