"""The wiki builder reads the pinned imported text and applies our corrections (BRODIABLO/Diablo#2064)."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import build_wiki  # noqa: E402
from wiki import content, corrections, source  # noqa: E402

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


FIXTURES = ROOT / "pd2rx/tests/fixtures/wiki"


class Content(unittest.TestCase):
    """Sample tables, wiki pages and a correction, from input to the content file."""

    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.folder = Path(temp.name)

        def git(*args):
            return subprocess.run(["git", "-C", temp.name, "-c", "user.name=t", "-c", "user.email=t@t", *args],
                                  check=True, capture_output=True, text=True).stdout.strip()

        git("init", "-q")
        (cls.folder / "pages").mkdir()
        for name in ("RWHelms", "RWChests", "RWShields", "RWQuivers", "RWWeapons", "Elemental_Skills"):
            sample = FIXTURES / f"{name}.wiki"
            text = sample.read_text(encoding="utf-8") if sample.exists() else ""
            (cls.folder / "pages" / f"{name}.wiki").write_text(text, encoding="utf-8", newline="\n")
        git("add", ".")
        git("commit", "-q", "-m", "import")
        cls.pin = git("rev-parse", "HEAD")
        body = source.sections((FIXTURES / "Elemental_Skills.wiki").read_text(encoding="utf-8"), 2)["Hurricane"]
        cls.entry = {"page": "Elemental Skills", "section": "Hurricane", "wiki_sha": corrections.fingerprint(body),
                     "find": "lasts a while", "text": "lasts 60 seconds", "why": "The skill table says so."}

    def build(self, checkout=True, **changes):
        return content.build(FIXTURES / "root", [{**self.entry, **changes}],
                             self.folder if checkout else None, self.pin)

    def entry_of(self, built, topic):
        return built["topics"][topic]["pages"][0]["entries"][0]

    def test_numbers_come_from_the_tables(self):
        built, _ = self.build()
        runeword, skill = self.entry_of(built, 0), self.entry_of(built, 1)
        self.assertEqual([x["text"] for x in runeword["variants"][0]["lines"]], ["+[6-10] to Strength", "+2 to Mana"])
        self.assertEqual(runeword["required_level"], 13)
        duration = next(r for r in skill["rows"] if r["label"] == "Duration (seconds)")
        self.assertEqual(duration["values"][:2], ["60", "63"])
        self.assertEqual(skill["synergies"], [{"skill": "Tornado", "percent": "13", "source": "pd2rx"}])

    def test_wiki_values_stand_beside_ours_and_the_unknown_one_is_not_checked(self):
        built, report = self.build()
        rows = self.entry_of(built, 0)["variants"][0]["compared"]
        self.assertEqual(rows[0], {"before": "+3 to Strength", "line": 0})
        self.assertEqual(rows[1], {"before": "+1 to Luck", "wiki": "+2 to Luck", "checked": False})
        self.assertTrue(any("+[5-9]" in line for line in report["differences"]))

    def test_the_correction_is_applied_and_marked(self):
        built, report = self.build()
        notes = self.entry_of(built, 1)["imported"]["notes"]
        self.assertIn({"text": "The storm lasts 60 seconds.", "corrected": True}, notes)
        self.assertTrue(self.entry_of(built, 1)["corrections"][0]["corrected"])
        self.assertEqual((len(report["applied"]), report["flagged"]), (1, []))

    def test_a_changed_section_flags_the_correction(self):
        built, report = self.build(wiki_sha="0" * 16)
        self.assertIn({"text": "The storm lasts a while.", "corrected": False},
                      self.entry_of(built, 1)["imported"]["notes"])
        self.assertEqual((report["applied"], len(report["flagged"])), ([], 1))

    def test_the_build_without_the_imported_text_keeps_numbers_and_corrections(self):
        built, report = self.build(checkout=False)
        self.assertEqual((built["imported_text"], report["imported_text"]), (None, "absent"))
        self.assertNotIn("imported", self.entry_of(built, 1))
        self.assertTrue(self.entry_of(built, 1)["corrections"])

    def test_two_runs_write_identical_files(self):
        outputs = []
        for name in ("one", "two"):
            build_wiki.main(["content", str(self.folder / name), "--root", str(FIXTURES / "root")])
            outputs.append([(self.folder / name / f).read_bytes() for f in ("content.json", "report.json")])
        self.assertEqual(outputs[0], outputs[1])


if __name__ == "__main__":
    unittest.main()
