"""The wiki builder reads the pinned imported text and applies our corrections (BRODIABLO/Diablo#2064)."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import build_wiki  # noqa: E402
from wiki import content, corrections, source  # noqa: E402
from wiki.topics import druid_elemental, runewords  # noqa: E402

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


class Matching(unittest.TestCase):
    """The same line in other words pairs up; a different number or a missing line stays a difference."""

    def compare(self, lines, rows):
        context = SimpleNamespace(report={"differences": []})
        return runewords.compare(context, "here", lines, rows), context.report["differences"]

    def test_the_same_line_in_other_words_is_no_difference(self):
        for ours, wiki in (("Increase Maximum Life by 5%", "Increase Maximum Life 5%"),
                           ("+2 to Druid Skill Levels", "+2 to Druid Skills"),
                           ("Replenish Life -5", "Drain Life -5"),
                           ("You May Apply An Additional Curse", "+1 to Maximum Curses"),
                           ("Repairs 1 Durability in 4 Seconds", "Repairs 1 Durability Every 4 Seconds")):
            with self.subTest(wiki):
                self.assertEqual(self.compare([ours], [("", wiki)]), ([{"before": "", "lines": [0]}], []))

    def test_a_different_number_or_sign_stays_a_difference(self):
        for ours, wiki in (("+75% Enhanced Defense", "+50% Enhanced Defense"),
                           ("Requirements 15%", "Requirements -15%")):
            with self.subTest(wiki):
                self.assertEqual(self.compare([ours], [("", wiki)])[1], [f"here: wiki {wiki}, pd2rX {ours}"])

    def test_lines_only_one_side_has_are_both_reported(self):
        rows, differences = self.compare(["+1 to Light Radius"], [("", "+2 to Luck")])
        self.assertEqual(rows, [{"before": "", "wiki": "+2 to Luck", "checked": False}, {"before": "", "lines": [0]}])
        self.assertEqual(differences, ["here: only the wiki says +2 to Luck",
                                       "here: only pd2rX says +1 to Light Radius"])

    def test_the_line_with_the_same_numbers_is_taken_first(self):
        rows, differences = self.compare(["Attacker Takes Damage of 9", "Attacker Takes Damage of 20"],
                                         [("", "Attacker Takes Damage of 20"), ("", "Attacker Takes Damage of 9")])
        self.assertEqual(([r["lines"] for r in rows], differences), ([[1], [0]], []))

    def test_one_wiki_line_can_stand_for_two_of_ours(self):
        for ours, wiki in ((["Level 1 Blink (5 Charges)", "Replenish 1 Charge in 3 Seconds"],
                            "Level 1 Blink (5 Charges) Replenish 1 Charge in 3 Seconds"),
                           (["+280 to Minimum Damage", "+[320-360] to Maximum Damage"],
                            "Adds 280 to [320-360] Damage")):
            with self.subTest(wiki):
                self.assertEqual(self.compare(ours, [("", wiki)]), ([{"before": "", "lines": [0, 1]}], []))

    def test_a_line_about_other_weapons_leaves_and_hands_on_its_old_value(self):
        rows = [("5% Chance to Cast Level 23 Nova on Striking",
                 "8% Chance to Cast Level 35 Nova on Striking (Non-Staves Only)"),
                ("", "8% Chance to Cast Level 35 Nova on Casting (Staves Only)")]
        self.assertEqual(runewords.for_types(rows, ["Staff"], ["Sword"]), [[rows[0][0], rows[1][1]]])
        self.assertEqual(runewords.for_types(rows, ["Sword"], ["Staff"]), [list(rows[0])])
        self.assertEqual(runewords.for_types([("old", "+3 to Nova (Non-Staves Only)")], ["Staff"], ["Sword"]),
                         [["old", "Removed"]])

    def test_a_skill_row_names_the_first_level_that_differs(self):
        self.assertEqual(druid_elemental.differing_level("Cold Damage (max)", ["50", "54"], ["50", "57"]), 2)
        self.assertIsNone(druid_elemental.differing_level("Cold Damage (max)", ["50", "54"], ["50", "55"]))


class SummedLines(unittest.TestCase):
    """Lines of several sources, summed as the game's tooltip sums them."""

    def merged(self, own):
        gen = SimpleNamespace(props={"dmg-pois": {"func1": "15"}, "ignore-ac": {"func1": "1"}})
        properties = SimpleNamespace(gen=gen, lines=lambda *cells: [cells])
        return runewords.merged(properties, "helmMod", own, [], {})

    def test_two_poison_sources_add_their_damage_and_average_their_length(self):
        self.assertEqual(self.merged([["dmg-pois", "50", "1024", "1024"], ["dmg-pois", "125", "154", "154"]]),
                         [("dmg-pois", "87", "1178", "1178")])

    def test_a_flag_that_two_sources_give_shows_once(self):
        self.assertEqual(self.merged([["ignore-ac", "", "1", "1"]] * 2), [("ignore-ac", "", "1", "1")])

    def test_quivers_take_the_runes_shield_columns(self):
        self.assertEqual({page: prefix for page, *_, prefix in runewords.PAGES}["RWQuivers"], "shieldMod")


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
        self.assertEqual(rows[0], {"before": "+3 to Strength", "lines": [0]})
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
