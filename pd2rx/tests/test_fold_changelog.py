"""Tests for pd2rx/tools/fold_changelog.py. Run: python -m unittest discover -s pd2rx/tests"""

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import fold_changelog as fc  # noqa: E402

OLD = """# pd2rX changelog

Intro.

## Unreleased

#### Bug Fixes

- Old fix.

## 0.1.0 (2026-01-01)

#### Skills

- Released skill.
"""


class Fold(unittest.TestCase):
    def test_fragment_folds_under_its_category_above_older_bullets(self):
        out = fc.fold(OLD, [("5-a.md", "#### Bug Fixes\n\n- New fix.\n")])
        self.assertIn("## Unreleased\n\n#### Bug Fixes\n\n- New fix.\n- Old fix.\n\n## 0.1.0", out)

    def test_new_category_is_appended_and_uncategorized_goes_to_changes(self):
        out = fc.fold(OLD, [("6-b.md", "#### Skills\n\n- Skill.\n"), ("7-c.md", "- Plain.\n")])
        unreleased = out.split("## 0.1.0")[0]
        self.assertLess(unreleased.index("#### Bug Fixes"), unreleased.index("#### Skills"))
        self.assertLess(unreleased.index("#### Skills"), unreleased.index("#### Changes"))
        self.assertIn("#### Changes\n\n- Plain.\n", unreleased)

    def test_released_sections_are_untouched(self):
        out = fc.fold(OLD, [("5-a.md", "- X.\n")])
        self.assertTrue(out.endswith("## 0.1.0 (2026-01-01)\n\n#### Skills\n\n- Released skill.\n"))

    def test_creates_unreleased_in_an_empty_changelog(self):
        out = fc.fold("", [("5-a.md", "#### Items\n\n- Thing.\n")])
        self.assertTrue(out.startswith("# pd2rX changelog"))
        self.assertIn("## Unreleased\n\n#### Items\n\n- Thing.\n", out)

    def test_unreleased_inserted_above_the_first_release(self):
        out = fc.fold("# T\n\n## 0.1.0\n\n- r\n", [("5-a.md", "- X.\n")])
        self.assertLess(out.index("## Unreleased"), out.index("## 0.1.0"))

    def test_repeated_bullet_is_not_added_twice(self):
        out = fc.fold(OLD, [("5-a.md", "#### Bug Fixes\n\n- Old fix.\n")])
        self.assertEqual(out.count("Old fix."), 1)

    def test_folding_is_stable(self):
        once = fc.fold(OLD, [("5-a.md", "- X.\n")])
        self.assertEqual(fc.fold(once, []), once)

    def test_malformed_fragment_raises(self):
        with self.assertRaises(fc.FragmentError):
            fc.fold(OLD, [("5-a.md", "just prose\n")])
        with self.assertRaises(fc.FragmentError):
            fc.fold(OLD, [("5-a.md", "#### Bug Fixes\n")])


class RunOnDisk(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.repo = Path(self.tmp.name)
        (self.repo / "pd2rx/changelog.d").mkdir(parents=True)
        (self.repo / "pd2rx/changelog.d/README.md").write_text("format\n")
        (self.repo / fc.CHANGELOG).write_text(OLD, encoding="utf-8")

    def tearDown(self):
        self.tmp.cleanup()

    def fragment(self, name, text):
        (self.repo / "pd2rx/changelog.d" / name).write_text(text, encoding="utf-8")

    def test_folds_and_deletes_fragments_but_keeps_the_readme(self):
        self.fragment("5-a.md", "#### Bug Fixes\n\n- New fix.\n")
        self.fragment("6-b.md", "#### Skills\n\n- New skill.\n")
        code, _ = fc.run(self.repo)
        self.assertEqual(code, 0)
        text = (self.repo / fc.CHANGELOG).read_text(encoding="utf-8")
        self.assertIn("- New fix.\n- Old fix.", text)
        self.assertIn("#### Skills\n\n- New skill.\n\n## 0.1.0", text)
        self.assertEqual([p.name for p in (self.repo / "pd2rx/changelog.d").iterdir()], ["README.md"])

    def test_nothing_to_fold_changes_nothing(self):
        code, message = fc.run(self.repo)
        self.assertEqual((code, message), (0, "nothing to fold"))
        self.assertEqual((self.repo / fc.CHANGELOG).read_text(encoding="utf-8"), OLD)

    def test_malformed_fragment_keeps_everything(self):
        self.fragment("5-a.md", "- Good.\n")
        self.fragment("6-b.md", "oops\n")
        code, _ = fc.run(self.repo)
        self.assertEqual(code, 1)
        self.assertEqual((self.repo / fc.CHANGELOG).read_text(encoding="utf-8"), OLD)
        self.assertTrue((self.repo / "pd2rx/changelog.d/5-a.md").exists())

    def test_dry_run_writes_nothing(self):
        self.fragment("5-a.md", "- Good.\n")
        code, out = fc.run(self.repo, dry_run=True)
        self.assertEqual(code, 0)
        self.assertIn("- Good.", out)
        self.assertTrue((self.repo / "pd2rx/changelog.d/5-a.md").exists())


if __name__ == "__main__":
    unittest.main()
