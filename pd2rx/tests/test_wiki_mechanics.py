import json
import re
import sys
import tempfile
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import content, corrections  # noqa: E402
from wiki.site import mechanics as site_mechanics  # noqa: E402
from wiki.topics import _mechanics_wikitext as wikitext  # noqa: E402
from wiki.topics import mechanics  # noqa: E402

PAGE = (Path(__file__).parent / "test_wiki_mechanics_general.wiki").read_text(encoding="utf-8")
# the lines of PAGES-READY.md's "General Changes" corrections table, one number per row
ROWS = (12, 39, 40, 41, 42, 50, 59, 60, 62, 64, 65, 84, 90, 91, 98, 107, 107, 122, 131, 135, 137, 139, 171, 231, 234)
# the same for its "Game Mechanics" table; 135 and 170 and 371 and 481 are more than one change
GAME_PAGE = (Path(__file__).parent / "test_wiki_mechanics_game.wiki").read_text(encoding="utf-8")
GAME_ROWS = (8, 9, 31, 39, 81, 85, 90, 135, 135, 170, 170, 294, 298, 300, 334, 371, 371, 382, 392, 401, 426,
             467, 477, 479, 481, 481, 481, 481, 518, 520, 574, 630)


def context(tree=None):
    found = content.Context(ROOT, content.load_corrections(ROOT / "pd2rx/wiki/corrections"), None, None)
    if tree:
        found.gen.tables.root = Path(tree)
    return found


class MechanicsTopic(unittest.TestCase):
    def test_density_stands_under_general_balancing(self):
        page = next(p for p in mechanics.build(context())["pages"] if p["id"] == "General Changes")
        self.assertEqual([entry["name"] for entry in page["entries"]], ["General Balancing"])
        rows = page["entries"][0]["blocks"][0]["rows"]
        self.assertEqual([r[0] for r in rows[1:]], list(mechanics.ZONES))
        self.assertTrue(all(r[1].isdigit() for r in rows[1:]))

    def test_no_pages_without_the_tables(self):
        with tempfile.TemporaryDirectory() as tree:
            (Path(tree) / "files/data/global/excel").mkdir(parents=True)
            self.assertEqual(mechanics.build(context(tree))["pages"], [])


class Wikitext(unittest.TestCase):
    def test_paragraphs_lists_headings_and_links(self):
        body = ("<noinclude>One [[Zones#Level|zones]]\nline.</noinclude>\n\n* ''.kills'' and [[All Items]]\n"
                "** [[#Here|below]]\n==== Sub ====\n: Also see: [[Bugs]]\n")
        self.assertEqual(wikitext.blocks(body), [
            {"type": "p", "text": "One [[Zones|zones]] line."},
            {"type": "ul", "items": [".kills and [[All Items]]"], "depth": 0},
            {"type": "ul", "items": ["below"], "depth": 1},
            {"type": "h3", "text": "Sub"},
            {"type": "p", "text": "Also see: [[Bugs]]"}])

    def test_table_repeats_spanned_cells(self):
        body = ('{| class="wikitable"\n! Level !! colspan="2" | Damage\n|-\n| rowspan="2" | 1 || [[A|a]] || 3\n'
                "|-\n| 4\n| 5\n|}\n")
        self.assertEqual(wikitext.blocks(body), [{"type": "table", "rows": [
            ["Level", "Damage", "Damage"], ["1", "[[A|a]]", "3"], ["1", "4", "5"]]}])

    def test_a_collapsed_box_draws_as_its_content(self):
        body = ('{| class="non-table mw-collapsible"\n|+ Example\n|-\n|\n* One\n\nText.\n{| class="wikitable"\n'
                "! A\n|-\n| 1\n|}\n|}\nAfter.\n")
        self.assertEqual(wikitext.blocks(body), [
            {"type": "h3", "text": "Example"},
            {"type": "ul", "items": ["One"], "depth": 0},
            {"type": "p", "text": "Text."},
            {"type": "table", "rows": [["A"], ["1"]]},
            {"type": "p", "text": "After."}])

    def test_indented_lines_are_lists_or_paragraphs_of_their_own(self):
        self.assertEqual(wikitext.blocks(":CC = chance\nTotal\n:* One\n:: Two\n"), [
            {"type": "p", "text": "CC = chance"},
            {"type": "p", "text": "Total"},
            {"type": "ul", "items": ["One"], "depth": 0},
            {"type": "p", "text": "Two"}])

    def test_a_coloured_word_keeps_its_neighbours(self):
        body = '[<span class="a">Life</span>/<span class="b">Mana</span>] one<br />two'
        self.assertEqual(wikitext.inline(body), "[Life/Mana] one two")

    def test_sections_end_at_the_next_heading(self):
        found = wikitext.sections("intro\n== A ==\na\n=== B ===\nb\n==== C ====\nc\n")
        self.assertEqual([(level, name) for level, name, _ in found], [(0, None), (2, "A"), (3, "B")])
        self.assertIn("==== C ====", found[2][2])


class GeneralChangesCorrections(unittest.TestCase):
    TITLE, TEXT, SHEET = "General Changes", PAGE, ROWS

    def setUp(self):
        path = ROOT / "pd2rx/wiki/corrections/mechanics.json"
        self.entries = [e for e in json.loads(path.read_text(encoding="utf-8")) if e["page"] == self.TITLE]

    def test_every_row_of_the_fact_sheet_has_its_correction(self):
        found = (re.match(r"PAGES-READY line (\d+):", e["why"]) for e in self.entries)
        self.assertEqual(Counter(int(m[1]) for m in found if m), Counter(self.SHEET))

    def test_each_correction_applies_once_to_the_page(self):
        left = list(self.entries)
        for _level, name, body in wikitext.sections(self.TEXT):
            mine = [e for e in left if e["section"] == (name or mechanics.INTRO)]
            text, applied, flagged = corrections.apply(body, mine)
            self.assertEqual((flagged, len(applied)), ([], len(mine)), name)
            for entry in mine:
                left.remove(entry)
                if entry["text"] and entry["find"] not in entry["text"]:
                    self.assertNotIn(entry["find"], text, entry["why"])
                    self.assertIn(entry["text"], text, entry["why"])
        self.assertEqual(left, [])


class GameMechanicsCorrections(GeneralChangesCorrections):
    TITLE, TEXT, SHEET = "Game Mechanics", GAME_PAGE, GAME_ROWS

    def page_blocks(self):
        found = []
        for _level, name, body in wikitext.sections(self.TEXT):
            mine = [e for e in self.entries if e["section"] == (name or mechanics.INTRO)]
            found += wikitext.blocks(corrections.apply(body, mine)[0])
        return found

    def test_the_splash_tiers_are_drawn(self):
        drawn = json.dumps(self.page_blocks())
        for text in ("Your splash tier sets the base splash radius", "You and your mercenary have no limit"):
            self.assertIn(text, drawn)

    def test_no_markup_the_pages_cannot_draw_is_left(self):
        drawn = json.dumps(self.page_blocks())
        for markup in ("frac{", "lfloor", "{|", "|}", "omod", "theamazonbasin", "discord"):
            self.assertNotIn(markup, drawn)


class Headings(unittest.TestCase):
    def test_a_heading_stays_when_only_its_subsections_have_text(self):
        # Introduction, a chapter of subsections only, its two, a left-off chapter with a left-off subsection
        found = mechanics.shown([(0, False), (2, False), (3, False), (3, True), (2, False), (3, False), (2, True)])
        self.assertEqual(found, [0, 2, 0, 3, 0, 0, 2])


    def test_the_website_draws_a_heading_that_has_no_text_of_its_own(self):
        drawn = []

        class Page:
            def heading(self, level, name, entry):
                drawn.append(name)

        site_mechanics.render(Page(), {"name": "Chapter", "level": 2, "blocks": [], "links": {}}, None)
        self.assertEqual(drawn, ["Chapter"])


class SplitPages(unittest.TestCase):
    def test_game_mechanics_splits_at_a_section_of_the_wiki(self):
        entries = [{"name": name} for name in ("Introduction", "Crushing Blow", mechanics.SPLIT_AT, "Distance")]
        first, second = mechanics.split("Game Mechanics", entries)
        self.assertEqual(first[0], "Game Mechanics")
        self.assertEqual([(e["name"], e.get("level")) for e in first[1]],
                         [("Introduction", None), ("Crushing Blow", None), (mechanics.SPLIT_AT, 0), ("Distance", 0)])
        self.assertEqual((second[0], [e["name"] for e in second[1]]), (mechanics.SECOND, ["Open Wounds", "Distance"]))

    def test_a_page_without_that_section_stays_whole(self):
        entries = [{"name": "General Balancing"}]
        self.assertEqual(mechanics.split("General Changes", entries), [("General Changes", entries)])


if __name__ == "__main__":
    unittest.main()
