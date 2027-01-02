"""Plugin build folder kept between CI runs (pd2rx/tools/kept_build.py)."""

import re
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "pd2rx" / "tools"), str(ROOT / "pd2rx" / "tests")]
import git_fixture  # noqa: E402
import kept_build  # noqa: E402

SOURCE, GENERATOR, TABLE = (str.join("/", parts) for parts in (("plugin", "a.cpp"), ("plugin", "gen.py"), ("files", "table.txt")))
FILES = {"plugin/CMakeLists.txt": "project(x)\n", SOURCE: "int a;\n", GENERATOR: "print()\n", "toolkit.version": "1\n",
         TABLE: "t\n"}


def put(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


class Kept(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.repo, self.cache = Path(temp.name) / "repo", Path(temp.name) / "cache"
        for name, text in FILES.items():
            put(self.repo / name, text)
        self.git("init", "-q")
        self.git("add", "-A")
        compiler = mock.patch.object(kept_build, "compiler", lambda: self.compiler)
        self.compiler = ["14.44"]
        compiler.start()
        self.addCleanup(compiler.stop)
        put(self.repo / "plugin/build/CMakeCache.txt", "cache")
        put(self.repo / "plugin/build/a.obj", "object")

    def git(self, *args):
        git_fixture.run(["git", "-C", str(self.repo), "-c", "core.autocrlf=false", *args], check=True, capture_output=True)

    def back(self):
        kept_build.restore(self.repo, self.cache)
        return (self.repo / "plugin/build/a.obj").is_file()

    def change(self, name, text="new\n"):
        put(self.repo / name, text)
        self.git("add", "-A", "--", name)

    def test_a_kept_folder_comes_back_once(self):
        kept_build.keep(self.repo, self.cache)
        self.assertFalse((self.repo / "plugin/build").exists())
        self.assertTrue(self.back())
        self.assertFalse((self.cache / kept_build.RECORD).exists(), "a build that is cancelled now must not be trusted")

    def test_changed_sources_and_tables_keep_it(self):
        kept_build.keep(self.repo, self.cache)
        for name in (SOURCE, f"{SOURCE}.h", TABLE, f"pd2rx/wiki/{SOURCE}"):
            self.change(name)
        self.assertTrue(self.back())

    def test_anything_else_in_the_build_starts_from_nothing(self):
        for name in ("plugin/CMakeLists.txt", GENERATOR, f"{SOURCE}.sql", "toolkit.version"):
            with self.subTest(name):
                put(self.repo / "plugin/build/CMakeCache.txt", "cache")
                kept_build.keep(self.repo, self.cache)
                self.change(name, name)
                self.assertFalse(self.back())

    def test_another_compiler_starts_from_nothing(self):
        kept_build.keep(self.repo, self.cache)
        self.compiler = ["14.50"]
        self.assertFalse(self.back())

    def test_no_or_a_broken_record_starts_from_nothing(self):
        self.assertIn("no configured", kept_build.keep(self.repo / "missing", self.cache))
        kept_build.keep(self.repo, self.cache)
        (self.cache / kept_build.RECORD).write_text("{", encoding="utf-8")
        self.assertFalse(self.back())


class Real(unittest.TestCase):
    def test_every_script_the_build_files_run_is_followed_or_ends_the_folder(self):
        """A generator outside plugin/ that CMakeLists.txt names has to be in ALSO; the two ctest scripts run each time."""
        text = (ROOT / "plugin/CMakeLists.txt").read_text(encoding="utf-8")
        named = {f"tools/{name}" for name in re.findall(r"\.\./tools/([\w/]+\.py)", text)}
        self.assertIn("tools/guest_item_grid.py", named)
        self.assertEqual(named - set(kept_build.ALSO), {"tools/check_plugin_repro.py", "tools/entry_uses.py"})


if __name__ == "__main__":
    unittest.main()
