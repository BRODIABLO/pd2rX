"""The wiki builder reads the pinned imported text and applies our corrections (BRODIABLO/Diablo#2064)."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import corrections, source  # noqa: E402

SAMPLE = (ROOT / "pd2rx/tests/fixtures/wiki/Sample_Skills.wiki").read_text(encoding="utf-8")


def correction(sha):
    return {"page": "Sample Skills", "section": "Hurricane", "wiki_sha": sha,
            "find": "lasts a while", "text": "lasts 60 seconds", "why": "The skill table says so."}


class Corrections(unittest.TestCase):
    def setUp(self):
        self.body = source.sections(SAMPLE, 2)["Hurricane"]

    def test_a_matching_correction_is_applied_and_reported(self):
        entry = correction(corrections.fingerprint(self.body))
        text, applied, flagged = corrections.apply(self.body, [entry])
        self.assertIn("lasts 60 seconds", text)
        self.assertEqual((applied, flagged), ([entry], []))

    def test_a_changed_section_flags_the_correction_and_keeps_the_text(self):
        entry = correction(corrections.fingerprint(self.body))
        changed = self.body + "\nNew line."
        text, applied, flagged = corrections.apply(changed, [entry])
        self.assertEqual((text, applied, flagged), (changed, [], [entry]))

    def test_missing_text_flags_the_correction(self):
        entry = {**correction(corrections.fingerprint(self.body)), "find": "not there"}
        self.assertEqual(corrections.apply(self.body, [entry])[2], [entry])

    def test_a_correction_needs_all_six_fields(self):
        with self.assertRaisesRegex(ValueError, "why"):
            corrections.apply(self.body, [{k: v for k, v in correction("x").items() if k != "why"}])


class PinnedText(unittest.TestCase):
    def test_pages_come_from_the_pinned_commit_not_the_working_copy(self):
        with tempfile.TemporaryDirectory() as folder:
            def git(*args):
                return subprocess.run(["git", "-C", folder, "-c", "user.name=t", "-c", "user.email=t@t", *args],
                                      check=True, capture_output=True, text=True).stdout.strip()

            git("init", "-q")
            (Path(folder) / "pages").mkdir()
            page = Path(folder) / "pages/Sample_Skills.wiki"
            page.write_text(SAMPLE, encoding="utf-8", newline="\n")
            git("add", ".")
            git("commit", "-q", "-m", "import")
            pin = git("rev-parse", "HEAD")
            page.write_text("edited", encoding="utf-8")
            self.assertEqual(source.page(folder, pin, "Sample Skills"), SAMPLE)
            with self.assertRaisesRegex(SystemExit, "does not have the pinned commit"):
                source.page(folder, "0" * 40, "Sample Skills")


if __name__ == "__main__":
    unittest.main()
