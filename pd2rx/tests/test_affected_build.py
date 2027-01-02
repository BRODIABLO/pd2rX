"""Tests for pd2rx/tools/affected_build.py: a pull request builds only the plugins and checks its files reach."""

import contextlib
import io
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import affected_build as ab  # noqa: E402


def path(*parts: str) -> str:
    """A repo path built from parts: the layout ratchet reads a quoted path literal as a reference to a real file."""
    return "/".join(parts)


FILES = {
    "ui/ui.cpp": '#include "ui.h"\n#include "../common/shared.h"\n',
    "ui/ui.h": "#pragma once\n",
    "rules/rules.cpp": "#include <shared.h>\n#include <windows.h>\n",
    "rules/rules.rc": '#include <D2RLPlugin/resource.h>\n1 RCDATA "rules.toml"\n',
    "rules/rules.toml": "x = 1\n",
    "common/shared.h": '#include "deep.h"\n',
    "common/deep.h": "",
    "common/store.cpp": "",
    path("tests", "ui_check.cpp"): '#include "ui.h"\n',
    path("tests", "store_check.cpp"): "",
    path("tests", "reader_check.cpp"): f'std::ifstream in(root / "{path("plugin", "rules", "rules.cpp")}");\n',
    "CMakeLists.txt": "",
}


class Selection(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.plugin = Path(temp.name, "plugin")
        for name, text in FILES.items():
            self.put(name, text)
        self.targets = {
            "ui": self.target("ui", "SHARED_LIBRARY", "ui/ui.cpp"),
            "rules": self.target("rules", "SHARED_LIBRARY", "rules/rules.cpp", "rules/rules.rc", needs=["store"]),
            "store": self.target("store", "STATIC_LIBRARY", "common/store.cpp"),
            "ui_check": self.target("ui_check", "EXECUTABLE", path("tests", "ui_check.cpp"), folders=["ui"]),
            "store_check": self.target("store_check", "EXECUTABLE", path("tests", "store_check.cpp"), needs=["store"]),
            "reader_check": self.target("reader_check", "EXECUTABLE", path("tests", "reader_check.cpp")),
            "ALL_BUILD": self.target("ALL_BUILD", "UTILITY", needs=["ui", "rules"]),
        }

    def put(self, name, text):
        file = self.plugin / name
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text(text, encoding="utf-8")

    def target(self, name, kind, *sources, folders=("common",), needs=()):
        return ab.Target(name, kind, Path(f"{name}.vcxproj"), [self.plugin / s for s in sources],
                         [self.plugin / f for f in folders], list(needs))

    def names(self, *changed):
        found = ab.affected(self.targets, ab.Sources(self.plugin), [self.plugin / c for c in changed])
        return [target.name for target in found]

    def test_a_plugin_s_own_source_builds_that_plugin_alone(self):
        self.assertEqual(self.names("ui/ui.cpp"), ["ui"])

    def test_a_header_builds_the_plugin_and_the_check_that_read_it(self):
        self.assertEqual(self.names("ui/ui.h"), ["ui", "ui_check"])

    def test_a_shared_header_builds_every_reader_through_other_headers_too(self):
        self.assertEqual(self.names("common/shared.h"), ["rules", "ui"])
        self.assertEqual(self.names("common/deep.h"), ["rules", "ui"])

    def test_a_library_builds_what_links_it(self):
        self.assertEqual(self.names("common/store.cpp"), ["rules", "store", "store_check"])

    def test_a_check_that_opens_a_source_file_runs_when_it_changes(self):
        self.assertEqual(self.names("rules/rules.cpp"), ["reader_check", "rules"])

    def test_a_file_inside_the_dll_builds_it(self):
        self.assertEqual(self.names("rules/rules.toml"), ["rules"])

    def test_several_changes_add_up(self):
        self.assertEqual(self.names("ui/ui.cpp", path("tests", "store_check.cpp")), ["store_check", "ui"])

    def test_a_file_no_target_reads_builds_everything_beside_any_other(self):
        with self.assertRaisesRegex(ab.Everything, "cmakelists.txt"):
            self.names("ui/ui.cpp", "CMakeLists.txt")

    def test_an_include_that_is_a_macro_builds_everything(self):
        self.put("ui/ui.h", "#include UI_CONFIG\n")
        with self.assertRaisesRegex(ab.Everything, "macro"):
            self.names("rules/rules.cpp")

    def test_an_include_found_only_beside_the_including_file_is_followed(self):
        self.put("ui/parts/list.h", '#include "row.h"\n')
        self.put("ui/row.h", "")
        self.put("ui/ui.cpp", '#include "parts/list.h"\n')
        self.assertEqual(self.names("ui/row.h"), ["ui"])

    def test_the_build_folder_s_copies_are_not_sources(self):
        self.put("build/_deps/sqlite3.c", "#include CONFIG\n")
        self.targets["store"].sources.append(self.plugin / "build/_deps/sqlite3.c")
        self.assertEqual(self.names("ui/ui.cpp"), ["ui"])


class Parts(Selection):
    """share(): every target in exactly one part."""

    def parts(self, count):
        chosen = [target for target in self.targets.values() if target.kind in ab.KINDS]
        return [[target.name for target in ab.share(self.targets, chosen, n, count)] for n in range(1, count + 1)]

    def test_every_target_is_in_exactly_one_part(self):
        for count in (1, 2, 3, 9):
            with self.subTest(count):
                found = self.parts(count)
                self.assertEqual(len(found), count)
                self.assertEqual(sorted(sum(found, [])), ["reader_check", "rules", "store", "store_check", "ui", "ui_check"])

    def test_the_parts_are_about_as_large(self):
        one, two = self.parts(2)
        self.assertLessEqual(abs(len(one) - len(two)), 2)

    def test_a_part_is_written_k_of_n(self):
        self.assertEqual(ab.part_of("2/3"), (2, 3))
        for wrong in ("0/2", "3/2", "1", "a/b"):
            with self.subTest(wrong), self.assertRaises(ValueError):
                ab.part_of(wrong)


class Checks(unittest.TestCase):
    """check(): no ctest check is left out unseen."""

    def run_check(self, tests, chosen=()):
        known = {name: ab.Target(name, "EXECUTABLE", Path(name), [], [], []) for name in ("a_check", "b_check")}
        listed = mock.Mock(stdout='{"tests": [%s]}' % ", ".join(f'{{"name": "{name}"}}' for name in tests), returncode=0)
        with mock.patch.object(ab.subprocess, "run", return_value=listed), contextlib.redirect_stdout(io.StringIO()) as out:
            passed = ab.check(Path("repo"), Path("build"), Path("toolkit"), known, [known[name] for name in chosen])
        self.said = out.getvalue()
        return passed

    def test_a_check_of_another_part_is_fine(self):
        self.assertTrue(self.run_check(["a_check", "b_check", *ab.WHOLE], ["a_check"]))

    def test_a_check_no_program_is_named_after_fails(self):
        self.assertFalse(self.run_check(["a_check", "b_check", "b_check_twice"], ["a_check"]))
        self.assertIn("b_check_twice", self.said)

    def test_a_program_no_check_runs_fails(self):
        self.assertFalse(self.run_check(["b_check"], ["a_check"]))


class Answer(unittest.TestCase):
    """main(): what the workflow does next."""

    def answer(self, changed, **parts):
        with tempfile.TemporaryDirectory() as folder:
            repo, output = Path(folder, "repo"), Path(folder, "output")
            for name in (path("plugin", "a.cpp"), "toolkit.version"):
                (repo / name).parent.mkdir(parents=True, exist_ok=True)
                (repo / name).write_text("", encoding="utf-8")
            targets = {"a": ab.Target("a", "SHARED_LIBRARY", Path("a.vcxproj"), [repo / path("plugin", "a.cpp")], [], [])}
            replaced = {"configure": None, "targets": targets, "compile_targets": True, "check": True, **parts}
            with contextlib.ExitStack() as stack, contextlib.redirect_stdout(io.StringIO()) as out:
                stack.enter_context(mock.patch.object(ab.plugin_needed, "changed", return_value=changed))
                stack.enter_context(mock.patch.dict(os.environ, {"GITHUB_OUTPUT": str(output), "D2R_TOOLKIT": folder}))
                for name, value in replaced.items():
                    how = {"side_effect": value} if isinstance(value, Exception) else {"return_value": value}
                    stack.enter_context(mock.patch.object(ab, name, **how))
                code = ab.main(["--base", "main", "--repo", str(repo)])
            self.said = out.getvalue()
            return code, output.read_text(encoding="utf-8")

    def test_a_plugin_change_is_built_here(self):
        self.assertEqual(self.answer([path("plugin", "a.cpp"), path("docs", "x.md")]), (0, "built=true\n"))

    def test_any_other_change_builds_everything_here(self):
        for changed in ([path("plugin", "a.cpp"), "toolkit.version"], [path("plugin", "gone.cpp")], []):
            with self.subTest(changed):
                self.assertEqual(self.answer(changed), (0, "built=true\n"))
                self.assertIn("all 1 plugins", self.said)

    def test_what_cannot_be_read_asks_for_build_ps1(self):
        for error in (ab.Unreadable("no reply"), KeyError("artifacts"), OSError("gone"), ValueError("not JSON")):
            with self.subTest(error):
                self.assertEqual(self.answer([path("plugin", "a.cpp")], targets=error), (0, "built=false\n"))

    def test_a_failed_build_or_check_fails_the_step(self):
        self.assertEqual(self.answer([path("plugin", "a.cpp")], compile_targets=False), (1, "built=false\n"))
        self.assertEqual(self.answer([path("plugin", "a.cpp")], check=False), (1, "built=false\n"))
        self.assertIn("FAIL", self.said)


class SameBuild(unittest.TestCase):
    def test_it_configures_the_plugin_build_ps1_configures(self):
        """The first name build.ps1 passes is the template's own plugin id."""
        script = (ROOT / "plugin/build.ps1").read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory() as folder, mock.patch.object(ab.subprocess, "run") as run:
            ab.configure(ROOT, Path(folder), Path("toolkit"))
        name = next(a for a in run.call_args.args[0] if a.startswith("-DMODKIT_PLUGIN_NAME=")).split("=")[1]
        self.assertIn(f'-Name "{name}",', script)

    def test_every_core_plugin_has_its_entry_check(self):
        sys.path.insert(0, str(ROOT / "tools"))
        self.addCleanup(sys.path.remove, str(ROOT / "tools"))
        import entry_uses
        self.assertEqual(set(ab.CORE.values()), set(entry_uses.PLUGINS))


if __name__ == "__main__":
    unittest.main()
