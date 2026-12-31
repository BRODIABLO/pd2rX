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
from wiki.topics import _mechanics_wikitext as wikitext  # noqa: E402
from wiki.topics import mechanics  # noqa: E402

PAGE = (Path(__file__).parent / "test_wiki_mechanics_general.wiki").read_text(encoding="utf-8")
# the lines of PAGES-READY.md's "General Changes" corrections table, one number per row
ROWS = (12, 39, 40, 41, 42, 50, 59, 60, 62, 64, 65, 84, 90, 91, 98, 107, 107, 122, 131, 135, 137, 139, 171, 231, 234)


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

    def test_sections_end_at_the_next_heading(self):
        found = wikitext.sections("intro\n== A ==\na\n=== B ===\nb\n==== C ====\nc\n")
        self.assertEqual([(level, name) for level, name, _ in found], [(0, None), (2, "A"), (3, "B")])
        self.assertIn("==== C ====", found[2][2])


class GeneralChangesCorrections(unittest.TestCase):
    def setUp(self):
        path = ROOT / "pd2rx/wiki/corrections/mechanics.json"
        self.entries = [e for e in json.loads(path.read_text(encoding="utf-8")) if e["page"] == "General Changes"]

    def test_every_row_of_the_fact_sheet_has_its_correction(self):
        found = (re.match(r"PAGES-READY line (\d+):", e["why"]) for e in self.entries)
        self.assertEqual(Counter(int(m[1]) for m in found if m), Counter(ROWS))

    def test_each_correction_applies_once_to_the_page(self):
        left = list(self.entries)
        for _level, name, body in wikitext.sections(PAGE):
            mine = [e for e in left if e["section"] == (name or mechanics.INTRO)]
            text, applied, flagged = corrections.apply(body, mine)
            self.assertEqual((flagged, len(applied)), ([], len(mine)), name)
            for entry in mine:
                left.remove(entry)
                if entry["text"] and entry["find"] not in entry["text"]:
                    self.assertNotIn(entry["find"], text, entry["why"])
                    self.assertIn(entry["text"], text, entry["why"])
        self.assertEqual(left, [])


if __name__ == "__main__":
    unittest.main()
