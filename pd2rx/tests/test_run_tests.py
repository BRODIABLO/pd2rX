"""Tests for pd2rx/tools/run_tests.py, the side-by-side test runner of pd2rx-ci (BRODIABLO/Diablo#2148)."""

import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "pd2rx" / "tools"), str(ROOT / "pd2rx" / "tests")]
import git_fixture  # noqa: E402
import run_tests  # noqa: E402

CHILD_READS = ("pd2rx/tools/run_tests.py", "pd2rx/tools/proofs.py")

PASSING = "import unittest\nclass T(unittest.TestCase):\n    def test_ok(self):\n        pass\n"


class Runner(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)

    def module(self, name, text=PASSING):
        (self.folder / f"{name}.py").write_text(text, encoding="utf-8")

    def run_all(self, **options):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            code = run_tests.run(self.folder, **options)
        self.output = out.getvalue()
        return code

    def test_every_module_runs_once_and_modules_import_their_neighbours(self):
        self.module("helper", "ANSWER = 42\n")
        self.module("test_a", "import helper\n" + PASSING.replace("pass", "self.assertEqual(helper.ANSWER, 42)"))
        for name in ("test_b", "test_c"):
            self.module(name)
        self.assertEqual(self.run_all(size=2), 0, self.output)
        self.assertIn("Ran 3 tests of 3 modules", self.output)

    def test_a_failing_test_fails_the_run_and_is_named_at_the_end(self):
        self.module("test_a", PASSING.replace("pass", "self.assertEqual(1, 2, 'the reason')"))
        self.module("test_b", PASSING.replace("pass", "raise KeyError('x')"))
        self.module("test_c")
        self.assertEqual(self.run_all(size=1), 1)
        end = self.output.splitlines()[-2:]
        self.assertEqual(sorted(end), ["ERROR: test_ok (test_b.T.test_ok)", "FAIL: test_ok (test_a.T.test_ok)"])
        self.assertIn("the reason", self.output)

    def test_a_slow_part_lists_its_slowest_tests(self):
        self.module("test_a", PASSING.replace("pass", "import time; time.sleep(0.05)"))
        with mock.patch.object(run_tests, "SLOW", 0.0):
            self.assertEqual(self.run_all(), 0, self.output)
        self.assertRegex(self.output, r"\n      \d+\.\d+s test_a\.T\.test_ok\n")

    def test_a_module_that_does_not_import_fails_the_run(self):
        self.module("test_a", "import no_such_module\n")
        self.assertEqual(self.run_all(), 1)
        self.assertIn("ERROR: test_a", self.output.splitlines()[-1])

    def test_a_process_that_dies_or_ends_early_fails_the_run(self):
        self.module("test_dies", "import os\nos._exit(3)\n")
        self.module("test_ends", "import os\nos._exit(0)\n")
        self.assertEqual(self.run_all(size=1), 1)
        self.assertEqual(sorted(self.output.splitlines()[-2:]),
                         ["FAIL: exit code 3 without a failing test, in test_dies", "FAIL: no test result, in test_ends"])

    def test_with_proofs_an_unchanged_module_is_left_out_and_a_failing_one_never(self):
        repo = self.folder
        self.folder = repo / "tests"
        self.folder.mkdir()
        self.module("test_a", "from pathlib import Path\n" + PASSING.replace(
            "pass", "self.assertTrue(Path(__file__).with_name('input.txt').read_text())"))
        self.module("test_b", PASSING.replace("pass", "self.fail()"))
        (self.folder / "input.txt").write_text("1", encoding="utf-8")
        git = ["git", "-C", str(repo), "-c", "user.name=t", "-c", "user.email=t@t"]

        def commit():
            git_fixture.run([*git, "add", "-A"], check=True, capture_output=True)
            git_fixture.run([*git, "commit", "-qm", "x"], check=True, capture_output=True)

        git_fixture.run([*git, "init", "-q"], check=True, capture_output=True)
        commit()
        store = tempfile.TemporaryDirectory()
        self.addCleanup(store.cleanup)
        options = {"keep": Path(store.name), "skip": True}
        with mock.patch.object(run_tests, "REPO", repo):
            self.assertEqual(self.run_all(**options), 1)
            self.assertIn("Ran 2 tests of 2 modules", self.output)
            self.assertEqual(self.run_all(**options), 1)
            self.assertIn("1 modules left out: each passed before with the same inputs: test_a", self.output)
            self.assertIn("Ran 1 tests of 1 modules", self.output)
            self.assertEqual(self.run_all(keep=options["keep"]), 1)
            self.assertIn("Ran 2 tests of 2 modules", self.output)
            (self.folder / "input.txt").write_text("2", encoding="utf-8")
            commit()
            self.assertEqual(self.run_all(**options), 1)
            self.assertRegex(self.output, "run test_a: .*input.txt changed")

    def test_an_empty_folder_or_one_with_packages_is_refused(self):
        with self.assertRaises(ValueError):
            run_tests.modules(self.folder)
        self.module("test_a")
        (self.folder / "more").mkdir()
        (self.folder / "more" / "__init__.py").write_text("", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "more"):
            run_tests.modules(self.folder)


class OurFolders(unittest.TestCase):
    def test_the_parts_hold_every_test_file_of_both_folders_in_order(self):
        for folder in ("tools/tests", "pd2rx/tests"):
            with self.subTest(folder):
                names = run_tests.modules(ROOT / folder)
                self.assertEqual(names, sorted(f.stem for f in (ROOT / folder).glob("test*.py")))
                parts = run_tests.parts(names, run_tests.PART)
                self.assertEqual(sorted(n for p in parts for n in p), names)
                self.assertTrue(all(p == sorted(p) and len(p) <= run_tests.PART for p in parts))


if __name__ == "__main__":
    unittest.main()
