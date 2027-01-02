"""The wiki builder reads the pinned imported text and applies our corrections (BRODIABLO/Diablo#2064)."""

import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from html.parser import HTMLParser
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import build_wiki  # noqa: E402
from wiki import content, corrections, markup, menu, site, source  # noqa: E402
from wiki.game import font, pages  # noqa: E402
from wiki.topics import druid_elemental, runewords  # noqa: E402

CHILD_READS = ("pd2rx/tools/", "pd2rx/tests/fixtures/wiki/")  # the builds these tests start (pd2rx/tools/proofs.py)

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

    def test_a_doubled_leading_bar_is_not_part_of_the_old_value(self):
        body = "{|\n|-\n| | +1 to Luck || +2 to Luck\n|-\n| || +3 to Mana\n|}"
        self.assertEqual(runewords.wiki_rows(body), [("+1 to Luck", "+2 to Luck"), ("", "+3 to Mana")])

    def test_a_skill_row_names_the_first_level_that_differs(self):
        self.assertEqual(druid_elemental.differing_level("Cold Damage (max)", ["50", "54"], ["50", "57"]), 2)
        self.assertIsNone(druid_elemental.differing_level("Cold Damage (max)", ["50", "54"], ["50", "55"]))


class Synergies(unittest.TestCase):
    def test_a_flat_bonus_is_not_shown_as_a_percentage(self):
        self.assertEqual(druid_elemental.effect("%s: %+d Damage Absorbed per Level", "10"),
                         "+10 Damage Absorbed per Level")


class Changelog(unittest.TestCase):
    def test_the_link_to_the_original_game_is_no_change(self):
        body = ("{|\n|+ Changelog\n|-\n|Season 1:\n* A change\n<b>[https://wiki.example/x Vanilla Info]</b>\n|}")
        self.assertEqual(markup.changelog(body), [{"title": "Season 1", "lines": ["A change"]}])


class SummedLines(unittest.TestCase):
    """Lines of several sources, summed as the game's tooltip sums them."""

    def merged(self, own):
        gen = SimpleNamespace(props={"dmg-pois": {"func1": "15"}, "ignore-ac": {"func1": "1"}})
        properties = SimpleNamespace(gen=gen, lines=lambda *cells: [cells])
        return runewords.merged(properties, "helmMod", own, [], {})

    def test_two_poison_sources_add_their_damage_and_average_their_length(self):
        self.assertEqual(self.merged([["dmg-pois", "50", "1024", "1024"], ["dmg-pois", "125", "154", "154"]]),
                         [("dmg-pois", "87", "1178", "1178")])

    def test_cold_damage_adds_up_whatever_its_duration(self):
        self.assertEqual(self.merged([["dmg-elem", "", "430", "500"], ["dmg-cold", "75", "3", "14"]]),
                         [("dmg-fire", "", "430", "500"), ("dmg-ltng", "", "430", "500"),
                          ("dmg-cold", "", "433", "514")])

    def test_a_flag_that_two_sources_give_shows_once(self):
        self.assertEqual(self.merged([["ignore-ac", "", "1", "1"]] * 2), [("ignore-ac", "", "1", "1")])

    def test_quivers_take_the_runes_shield_columns(self):
        self.assertEqual({page: prefix for page, *_, prefix in runewords.PAGES}["RWQuivers"], "shieldMod")


FIXTURES = ROOT / "pd2rx/tests/fixtures/wiki"


class Samples(unittest.TestCase):
    """Sample tables, wiki pages and a correction in a repository of their own."""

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
        for name, folder in (("MediaWiki__Sidebar.wiki", "pages"), ("index.json", ".")):
            text = (FIXTURES / name).read_text(encoding="utf-8")
            (cls.folder / folder / name).write_text(text, encoding="utf-8", newline="\n")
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


class Content(Samples):
    """The content file."""

    def test_numbers_come_from_the_tables(self):
        built, _ = self.build()
        runeword, skill = self.entry_of(built, 0), self.entry_of(built, 1)
        self.assertEqual([x["text"] for x in runeword["variants"][0]["lines"]], ["+[6-10] to Strength", "+2 to Mana"])
        self.assertEqual(runeword["required_level"], 13)
        duration = next(r for r in skill["rows"] if r["label"] == "Duration (seconds)")
        self.assertEqual(duration["values"][:2], ["60", "63"])
        self.assertEqual(skill["synergies"], [{"skill": "Tornado", "value": "13", "effect": "+13% Damage per Level",
                                               "source": "pd2rx"}])

    def test_wiki_values_stand_beside_ours_and_the_unknown_one_is_not_checked(self):
        built, report = self.build()
        rows = self.entry_of(built, 0)["variants"][0]["compared"]
        self.assertEqual(rows[0], {"before": "+3 to Strength", "lines": [0]})
        self.assertEqual(rows[1], {"before": "+1 to Luck", "wiki": "+2 to Luck", "checked": False,
                                   "corrected": False})
        self.assertTrue(any("+[5-9]" in line for line in report["differences"]))

    def test_the_correction_is_applied_and_marked(self):
        built, report = self.build()
        notes = self.entry_of(built, 1)["imported"]["notes"]
        self.assertIn({"text": "The storm lasts 60 seconds.", "corrected": True, "checked": True}, notes)
        self.assertTrue(self.entry_of(built, 1)["corrections"][0]["corrected"])
        self.assertEqual((len(report["applied"]), report["flagged"]), (1, []))

    def test_a_changed_section_flags_the_correction(self):
        built, report = self.build(wiki_sha="0" * 16)
        self.assertIn({"text": "The storm lasts a while.", "corrected": False, "checked": False},
                      self.entry_of(built, 1)["imported"]["notes"])
        self.assertEqual((report["applied"], len(report["flagged"])), ([], 1))

    def confirmed(self, page, section, names, **changes):
        """(content, report) with a "checked" entry for the names of a section, tied to its present text."""
        level = 2 if page == "Elemental Skills" or section.startswith("Sample ") else 3
        text = (FIXTURES / f"{page.replace(' ', '_')}.wiki").read_text(encoding="utf-8")
        entry = {"page": page, "section": section, "checked": names, "why": "Read in the tables.",
                 "wiki_sha": corrections.fingerprint(source.sections(text, level)[section]), **changes}
        return content.build(FIXTURES / "root", [entry], self.folder, self.pin)

    def test_a_checked_entry_settles_values_notes_and_introductions_and_nothing_else(self):
        built, report = self.confirmed("Elemental Skills", "Hurricane", ["Radius"])
        imported = self.entry_of(built, 1)["imported"]
        self.assertEqual(imported["facts"], [{"label": "Radius", "value": "6 yards", "checked": True,
                                              "corrected": False}])
        self.assertEqual([n["checked"] for n in imported["notes"]], [False])
        self.assertEqual(report["flagged"], [])
        built, _ = self.confirmed("Elemental Skills", "Hurricane", ["The storm lasts"])
        self.assertEqual([n["checked"] for n in self.entry_of(built, 1)["imported"]["notes"]], [True])
        built, _ = self.confirmed("RWHelms", "Sample", ["+2 to Luck"])
        self.assertTrue(self.entry_of(built, 0)["variants"][0]["compared"][1]["checked"])
        built, report = self.confirmed("RWWeapons", "Sample Requirements", ["A first rule."])
        page = next(p for p in built["topics"][0]["pages"] if p["id"] == "RWWeapons")
        self.assertEqual([b["checked"] for b in page["imported_intro"][0]["blocks"]][:2], [True, False])
        self.assertEqual(report["flagged"], [])

    def test_a_checked_entry_is_flagged_when_its_section_changed_or_lacks_the_name(self):
        built, report = self.confirmed("Elemental Skills", "Hurricane", ["Radius"], wiki_sha="0" * 16)
        self.assertFalse(self.entry_of(built, 1)["imported"]["facts"][0]["checked"])
        self.assertEqual(len(report["flagged"]), 1)
        _, report = self.confirmed("Elemental Skills", "Hurricane", ["Radius", "Range"])
        self.assertEqual(report["flagged"], ["Elemental Skills / Hurricane: nothing there is named 'Range'"])

    def test_a_checked_entry_needs_its_reason_and_names(self):
        for changes in ({"why": ""}, {"checked": []}, {"checked": [""]}, {"checked": "Radius"}, {"text": "x"}):
            with self.subTest(changes), self.assertRaisesRegex(ValueError, "checked entry needs"):
                self.confirmed("Elemental Skills", "Hurricane", ["Radius"], **changes)

    def test_a_corrected_value_counts_as_checked_and_is_marked(self):
        built, _ = self.build(find="* '''Radius''': 6 yards", text="* '''Radius''': 7 yards")
        self.assertEqual(self.entry_of(built, 1)["imported"]["facts"],
                         [{"label": "Radius", "value": "7 yards", "checked": True, "corrected": True}])
        row = 'scope="row" | Wind Speed\n| '
        built, _ = self.build(find=row + "4 || 5", text=row + "3 || 4")
        self.assertEqual(self.entry_of(built, 1)["imported"]["rows"],
                         [{"label": "Wind Speed", "start": 1, "values": ["3", "4"], "checked": True, "corrected": True}])

    def test_a_correction_with_no_text_leaves_the_statement_out_and_marks_nothing(self):
        built, _ = self.build(find="* '''Radius''': 6 yards", text="")
        entry = self.entry_of(built, 1)
        self.assertEqual((entry["imported"]["facts"], entry["corrections"]), ([], []))
        self.assertEqual([n["corrected"] for n in entry["imported"]["notes"]], [False])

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


class Links(HTMLParser):
    """The ids, links and pictures of one page."""

    def __init__(self, text):
        super().__init__()
        self.ids, self.links, self.pictures, self.texts = [], [], [], []
        self.feed(text)

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        self.ids += [attrs["id"]] if "id" in attrs else []
        self.links += [attrs["href"]] if tag == "a" else []
        self.pictures += [attrs["src"]] if tag == "img" else []

    def handle_data(self, data):
        self.texts.append(data)


def raw_markup(folder):
    """Texts of a built site that still hold wiki markup."""
    return [f"{path.name}: {text.strip()[:80]}" for path in sorted(folder.glob("*.html"))
            for text in Links(path.read_text(encoding="utf-8")).texts
            if re.search(r"^\s*\*|'''|\[\[|\{\{", text, re.M)]


def broken_links(folder):
    """Links, anchors, search entries and pictures of a built site that lead nowhere, and repeated anchors."""
    pages = {path.name: Links(path.read_text(encoding="utf-8")) for path in sorted(folder.glob("*.html"))}
    index = json.loads((folder / "search.js").read_text(encoding="utf-8").removeprefix("const INDEX = ").rstrip(";\n"))
    wrong = [f"{name}: anchor {i} repeats" for name, page in pages.items() for i in set(page.ids)
             if page.ids.count(i) > 1]
    for name, links in [*((n, p.links) for n, p in pages.items()), ("search.js", [address for _, address in index])]:
        for link in links:
            target, _, anchor = link.partition("#")
            if not link.startswith("https://"):
                there = pages.get(target or name)
                if there is None or (anchor and anchor not in there.ids):
                    wrong.append(f"{name}: {link}")
    return wrong + [f"{name}: {src}" for name, page in pages.items() for src in page.pictures
                    if not (folder / src).is_file()]


class Site(Samples):
    """The same samples, from input to finished pages."""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        sprite = cls.folder / "root/files/data/hd/global/ui/spells/druid/drskillicon.sprite"
        sprite.parent.mkdir(parents=True)
        sprite.write_bytes(b"SpA1" + struct.pack("<HH8I", 31, 1, 62, 1, 0, 62, 0, 0, 248, 4) + bytes(range(248)))
        cls.site = cls.folder / "site"
        text = (FIXTURES / "RWWeapons.wiki").read_text(encoding="utf-8")
        intro = [{"page": "RWWeapons", "section": section, "checked": names, "why": "Sample text.",
                  "wiki_sha": corrections.fingerprint(source.sections(text, 2)[section])}
                 for section, names in (("Sample Requirements", ["A "]), ("Sample Changes", ["A change."]))]
        cls.built, _ = content.build(FIXTURES / "root", [cls.entry, *intro], cls.folder, cls.pin)
        cls.written = site.write(cls.built, cls.folder / "root", cls.site)

    def text(self, name):
        return (self.site / name).read_text(encoding="utf-8")

    def test_the_runeword_page_shows_old_and_new_values_side_by_side(self):
        page = self.text("RWHelms.html")
        self.assertIn('<h3 id="Sample">Sample</h3>', page)
        self.assertIn("<th>Before (LoD)</th><th>pd2rX</th>", page)
        self.assertIn("<td class=o>+3 to Strength</td><td class=n>+[6-10] to Strength</td>", page)
        self.assertIn("+2 to Luck (not checked)", page)
        self.assertIn("Sample note of our own.", page)

    def test_another_property_with_the_same_number_is_marked_as_changed(self):
        lines = [{"text": "Level 15 Desecrate"}, {"text": "7% Mana stolen per hit"}]
        table = site.runewords.table({"lines": lines, "compared": [
            {"before": "Level 15 Poison Explosion", "lines": [0]}, {"before": "7% Mana Stolen per Hit", "lines": [1]}]})
        self.assertIn("<td class=n>Level 15 Desecrate</td>", table)
        self.assertIn("<td>7% Mana stolen per hit</td>", table)

    def test_an_introduction_keeps_its_headings_and_nested_lists(self):
        expected = ('<h2 id="Sample_Requirements">Sample Requirements</h2><ul><li>A first rule.<ul><li>A nested rule, see '
                    'other.<ul><li>A deeper rule.</li></ul></li></ul></li><li>A second rule.</li></ul>'
                    '<p>A paragraph of our own.</p><h2 id="Sample_Changes">Sample Changes</h2><ul><li>A change.</li></ul>'
                    '<h2 id="Weapon_Runewords">Weapon Runewords</h2>')
        for name in ("RWWeapons.html", "All_Runewords.html"):
            with self.subTest(name):
                page = self.text(name)
                self.assertIn(expected, page)
                self.assertIn('<a href="#Sample_Changes">', page)
                self.assertNotIn("Not part of the introduction", page)

    def test_no_page_shows_raw_wiki_markup(self):
        self.assertEqual(raw_markup(self.site), [])

    def test_the_skill_page_shows_our_numbers_and_the_marked_correction(self):
        page = self.text("Elemental_Skills.html")
        self.assertIn('title="The skill table says so.">The storm lasts 60 seconds. (corrected for pd2rX)', page)
        self.assertIn("<th>Duration (seconds)</th><td>60</td><td>63</td>", page)
        self.assertIn("<li>Tornado: +13% Damage per Level</li>", page)

    def test_a_flagged_correction_leaves_the_page_as_the_wiki_has_it(self):
        pages = site.render(self.build(wiki_sha="0" * 16)[0], self.folder / "root")
        page = pages["Elemental_Skills.html"].decode("utf-8")
        self.assertIn('<p class="unc" title="From the PD2 wiki, not checked">The storm lasts a while.</p>', page)
        self.assertNotIn("(corrected for pd2rX)", page)

    def test_a_table_row_only_the_wiki_has_is_dimmed_or_marked_as_corrected(self):
        self.assertIn('<td class="unc" title="From the PD2 wiki, not checked">4</td>', self.text("Elemental_Skills.html"))
        row = 'scope="row" | Wind Speed\n| '
        built, _ = self.build(find=row + "4 || 5", text=row + "3 || 4")
        page = site.render(built, self.folder / "root")["Elemental_Skills.html"].decode("utf-8")
        self.assertIn('<td class="fix" title="Corrected for pd2rX">3</td>', page)

    def test_the_key_names_dimmed_text_only_while_a_value_is_unchecked(self):
        self.assertIn("is not checked yet", self.text("Elemental_Skills.html"))
        body = source.sections((FIXTURES / "Elemental_Skills.wiki").read_text(encoding="utf-8"), 2)["Hurricane"]
        radius = {"page": "Elemental Skills", "section": "Hurricane", "wiki_sha": corrections.fingerprint(body),
                  "checked": ["Radius", "Wind Speed"], "why": "Read in the tables."}
        built, _ = content.build(FIXTURES / "root", [self.entry, radius], self.folder, self.pin)
        pages = site.render(built, self.folder / "root")
        for name in ("Elemental_Skills.html", "All_Druid_Skills.html"):
            with self.subTest(name):
                page = pages[name].decode("utf-8")
                self.assertIn("are corrected for pd2rX.</p>", page)
                self.assertNotIn("not checked", page)
                self.assertIn("<li><b>Radius:</b> 6 yards</li>", page)

    def test_contents_are_numbered_and_every_link_and_anchor_exists(self):
        self.assertIn('<details class="toc" open><summary>Contents</summary><ul><li><a href="#Helm_Runewords">1 &nbsp;'
                      'Helm Runewords</a><ul><li><a href="#Sample">1.1 &nbsp;Sample</a>', self.text("RWHelms.html"))
        self.assertEqual(broken_links(self.site), [])

    def test_a_name_used_twice_gets_its_own_anchor_and_contents_link(self):
        page = site.Page("Twice", [])
        page.heading(2, "Dream")
        page.heading(2, "Dream")
        self.assertIn('<a href="#Dream_2">2 &nbsp;Dream</a>', page.contents())
        self.assertIn('<h2 id="Dream_2">', "".join(page.parts))

    def test_every_page_links_its_wiki_page_and_states_the_license(self):
        for name, title in (("index", "Main_Page"), ("RWHelms", "RWHelms"), ("Elemental_Skills", "Elemental_Skills"),
                            ("All_Runewords", "All_Runewords"), ("All_Druid_Skills", "All_Druid_Skills")):
            with self.subTest(name):
                foot = self.text(f"{name}.html").split('<div id="foot">')[1]
                self.assertIn(f'<a href="https://wiki.example/wiki/{title}">', foot)
                self.assertIn('<a href="https://creativecommons.org/licenses/by-sa/4.0/">CC BY-SA 4.0</a>', foot)
        foots = [path.read_text(encoding="utf-8").split('<div id="foot">')[1].count("CC BY-SA 4.0")  # Credits names it too
                 for path in self.site.glob("*.html")]
        self.assertEqual(set(foots), {1})

    def test_pictures_are_our_own_files_only(self):
        pictures = {src for path in self.site.glob("*.html")
                    for src in Links(path.read_text(encoding="utf-8")).pictures}
        self.assertEqual(len(pictures), 1)
        self.assertTrue(all(src.startswith("img/") for src in pictures))
        self.assertNotIn("url(", self.text("style.css"))
        picture = (self.site / pictures.pop()).read_bytes()
        self.assertEqual((picture[:4], struct.unpack(">II", picture[16:24])), (b"\x89PNG", (1, 1)))

    def test_the_menu_dims_unbuilt_pages_and_leaves_out_the_excluded_ones(self):
        for name in ("index.html", "RWHelms.html"):
            menu = self.text(name).split('<nav id="side">')[1].split("</nav>")[0]
            self.assertIn('<li><a href="RWHelms.html">Helms</a></li>', menu)
            self.assertIn('<li><a href="All_Druid_Skills.html">Druid</a></li>', menu)
            self.assertIn('<li><a href="index.html">Main Page</a></li>', menu)
            dimmed = re.findall(r'<span class="no"[^>]*>([^<]*)</span>', menu)
            self.assertEqual(dimmed, ["Maps", "Armor Bases", "Warlock", "Mercenary Skills"])
        for name in self.written:
            if name.endswith((".html", ".js")):
                for left_out in ("Guilds", "Dueling", "PvP", "Support FAQ", "Bugs", "Ladder"):
                    self.assertNotIn(left_out, self.text(name))

    def test_a_page_of_an_earlier_build_is_removed(self):
        folder = self.folder / "again"
        folder.mkdir()
        (folder / "Old.html").write_text("old", encoding="utf-8")
        self.assertEqual(site.write(self.built, self.folder / "root", folder), self.written)
        self.assertFalse((folder / "Old.html").exists())
        for name in self.written:
            self.assertEqual((folder / name).read_bytes(), (self.site / name).read_bytes())

    def test_the_site_needs_the_imported_text(self):
        with self.assertRaisesRegex(SystemExit, "no imported wiki text"):
            site.render(self.build(checkout=False)[0], self.folder / "root")

    def test_output_inside_the_checkout_must_be_ignored_by_git(self):
        self.assertTrue(build_wiki.ignored_or_outside(ROOT / "out/wiki"))
        self.assertTrue(build_wiki.ignored_or_outside(self.folder))
        self.assertFalse(build_wiki.ignored_or_outside(ROOT / "pd2rx/wiki/site"))


# A page group's files as pd2rx/docs/wiki.md describes them, for two groups that do not exist.
TOPIC = """\
ORDER = 900


def build(context):
    entries = [{"name": "Thing", "corrections": context.corrections("@ Page", "Thing")}]
    return {"id": "@", "title": "@", "kind": "@", "all_page": {"id": "All @", "title": "All @", "wiki_page": "All @",
                                                             "sections": ["@"]},
            "pages": [{"id": "@ Page", "title": "@ Page", "label": "@", "wiki_page": "@ Page", "entries": entries}]}
"""
SITE_RENDERER = """\
HEADING = 2
order = list


def key(entries):
    return ""


def render(page, entry, picture):
    page.add("<p>@ drawn</p>")
"""
GAME_RENDERER = """\
def page(font, topic, page):
    return "@", page["label"], page["title"], "@ drawn"
"""
BUILD = """\
import json, sys
sys.path.insert(0, "pd2rx/tools")
from pathlib import Path
from wiki import content, markup, menu, site
from wiki.game import pages
built, report = content.build(Path(sys.argv[1]), content.load_corrections(Path("pd2rx/wiki/corrections")))
groups = menu.build(Path(sys.argv[2]).read_text(encoding="utf-8"), menu.additions())
new = built["topics"][-2:]
web = [[page.parts for _, page in site.topic_pages(t, [], {}, None)] + [site.all_page(t["all_page"], [t], {}, None).parts]
       for t in new]
game = [made[-1] for made in pages.pages({"topics": new}, None)]
paired = [markup.key(f"{t['id']} words") == markup.key("same") for t in new]
print(json.dumps([built["topics"], groups, report["flagged"], web, game, paired]))
"""


class PageGroups(unittest.TestCase):
    """Page groups are written side by side (BRODIABLO/Diablo#2173)."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.repo = Path(temp.name)

    def put(self, path, text):
        (self.repo / path).parent.mkdir(parents=True, exist_ok=True)
        (self.repo / path).write_text(text, encoding="utf-8", newline="\n")

    def git(self, *args):
        command = ["git", "-C", str(self.repo), "-c", "user.name=t", "-c", "user.email=t@t", *args]
        return subprocess.run(command, check=True, capture_output=True, text=True).stdout.strip()

    def add_group(self, name):
        """A branch from the base that adds a group's page with its new kind, renderers, corrections, menu entry and
        wording pair, and drops its own `not_covered` file."""
        self.git("switch", "-q", "-c", name, "base")
        self.put(f"pd2rx/tools/wiki/topics/{name}.py", TOPIC.replace("@", name))
        self.put(f"pd2rx/wiki/corrections/{name}.json",
                 json.dumps([{"page": f"{name} Page", "section": "Thing", "text": f"{name} is right.", "why": "x"}]))
        self.put(f"pd2rx/wiki/menu/{name}.json",
                 json.dumps([{"group": "pd2rX", "target": f"{name} Page", "label": name}]))
        self.put(f"pd2rx/tools/wiki/site/{name}.py", SITE_RENDERER.replace("@", name))
        self.put(f"pd2rx/tools/wiki/game/renderers/{name}.py", GAME_RENDERER.replace("@", name))
        self.put(f"pd2rx/wiki/same_words/{name}.json", json.dumps([[f"{name} words", "same"]]))
        (self.repo / f"pd2rx/tools/wiki/not_covered/{name}.toml").unlink()
        self.git("add", "-A")
        self.git("commit", "-q", "-m", name)

    def test_two_groups_on_separate_branches_merge_without_a_conflict_and_build(self):
        for folder in ("pd2rx/tools", "pd2rx/wiki"):
            shutil.copytree(ROOT / folder, self.repo / folder, ignore=shutil.ignore_patterns("__pycache__"))
        for name in ("zz_one", "zz_two"):
            self.put(f"pd2rx/tools/wiki/not_covered/{name}.toml", f'ticket = 1\ntitle = "{name}"\ncovers = []\n')
        self.git("init", "-q")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "base")
        self.git("branch", "base")
        self.add_group("zz_one")
        self.add_group("zz_two")
        trees = []
        for first, second in (("zz_one", "zz_two"), ("zz_two", "zz_one")):
            self.git("switch", "-q", "-C", f"{first}-first", "base")
            self.git("merge", "-q", "--no-edit", first)
            self.git("merge", "-q", "--no-edit", second)  # raises on a conflict
            trees.append(self.git("rev-parse", "HEAD^{tree}"))
        self.assertEqual(trees[0], trees[1])
        sidebar = ROOT / "pd2rx/tests/fixtures/wiki/MediaWiki__Sidebar.wiki"
        said = subprocess.run([sys.executable, "-B", "-c", BUILD, str(ROOT / "pd2rx/tests/fixtures/wiki/root"),
                               str(sidebar)], cwd=self.repo, check=True, capture_output=True, text=True).stdout
        topics, groups, flagged, web, game, paired = json.loads(said)
        for name, drawn in zip(("zz_one", "zz_two"), web):
            self.assertEqual(str(drawn).count(f"<p>{name} drawn</p>"), 2)  # its own page and its "All" page
        self.assertEqual(game, ["zz_one drawn", "zz_two drawn"])
        self.assertEqual(paired, [True, True])
        added = {topic["id"]: topic["pages"][0]["entries"][0]["corrections"][0]["text"] for topic in topics[-2:]}
        self.assertEqual(added, {"zz_one": "zz_one is right.", "zz_two": "zz_two is right."})
        ours = next(group for group in groups if group["title"] == "pd2rX")
        self.assertEqual([entry["label"] for entry in ours["entries"]][-2:], ["zz_one", "zz_two"])
        self.assertFalse([line for line in flagged if "zz_" in line])

    def test_a_kind_without_a_renderer_stops_both_builds_and_is_named(self):
        topic = {"kind": "zz_none", "all_page": {"id": "All"}, "pages": [{"id": "A"}]}
        for build in (lambda: site.topic_pages(topic, [], {}, None), lambda: pages.pages({"topics": [topic]}, None)):
            with self.assertRaisesRegex(SystemExit, "no renderer for topic kind 'zz_none'"):
                build()

    def test_a_section_corrected_in_two_files_is_refused_and_both_are_named(self):
        self.put("first.json", json.dumps([correction("a"), correction("b")]))
        self.assertEqual(len(content.load_corrections(self.repo)), 2)
        self.put("second.json", json.dumps([{**correction("c"), "find": "another statement"}]))
        with self.assertRaises(SystemExit) as refused:
            content.load_corrections(self.repo)
        for said in ("first.json", "second.json", "Sample Skills / Hurricane"):
            self.assertIn(said, str(refused.exception))

    def test_the_old_single_file_is_refused_so_its_entries_are_not_left_out(self):
        self.put("corrections/one.json", "[]")
        self.put("corrections.json", "[]")
        with self.assertRaisesRegex(SystemExit, "corrections.json is no longer read"):
            content.load_corrections(self.repo / "corrections")

    def test_the_menu_keeps_the_wiki_order_and_places_each_addition(self):
        def entry(group, target, **where):
            return {"group": group, "target": target, "label": target, **where}

        text = "* Skills\n** All Druid Skills|Druid\n** Mercenary Skills|Mercenary Skills\n* Info\n** FAQ|FAQ"
        self.put("b.json", json.dumps([entry("Skills", "Later", before="Mercenary Skills")]))
        self.put("a.json", json.dumps([entry("Skills", "Earlier", before="Mercenary Skills"),
                                       entry("pd2rX", "Ours")]))
        built = menu.build(text, menu.additions(self.repo))
        self.assertEqual({group["title"]: [e["target"] for e in group["entries"]] for group in built},
                         {"Skills": ["All Druid Skills", "Earlier", "Later", "Mercenary Skills"],
                          "Info": ["FAQ"], "pd2rX": ["Ours"]})
        with self.assertRaisesRegex(SystemExit, "no group named 'Nowhere'"):
            menu.build(text, [entry("Nowhere", "Lost")])
        self.put("c.json", json.dumps([entry("Info", "Ours")]))
        with self.assertRaisesRegex(SystemExit, "a.json and c.json"):
            menu.additions(self.repo)


class InGame(unittest.TestCase):
    def shown(self, **marks):
        """{text: color} of an in-game skill page whose wiki row, synergy and note carry `marks`."""
        entry = {"name": "Gale", "icon_frame": 0, "description": "wind", "required_level": 1, "rows": [], "synergies": [],
                 "imported": {"order": 0, "facts": [], "synergies": [{"text": "A synergy", **marks}],
                              "rows": [{"label": "A row", "start": 1, "values": ["7"] * 60, **marks}],
                              "notes": [{"text": "A note", **marks}]}}
        column = pages.skill_page(font.load(ROOT), {"entries": [entry]}, "icons")
        return {line: child["fields"]["style"]["fontColor"] for child in column.children
                if "text" in child["fields"] for line in child["fields"]["text"].split("\n")}

    def test_only_an_unchecked_statement_is_grey_and_only_then_the_key_names_grey(self):
        key = "Grey: from the PD2 wiki, not checked."
        for marks, color in (({"checked": False, "corrected": False}, pages.GREY),
                             ({"checked": True, "corrected": False}, pages.WHITE),
                             ({"checked": True, "corrected": True}, pages.GREEN)):
            with self.subTest(marks):
                shown = self.shown(**marks)
                self.assertEqual([shown[x] for x in ("A row", "A synergy", "- A note")], [color] * 3)
                self.assertEqual(key in shown, color == pages.GREY)


if __name__ == "__main__":
    unittest.main()
