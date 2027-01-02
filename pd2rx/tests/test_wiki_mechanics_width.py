"""No table or label of the mechanics pages is shrunk or cut in game (BRODIABLO/Diablo#2077).

The in-game renderer makes a text smaller until it fits its room, and below 28 points it is hard to read at
720p. A column too narrow for a word breaks that word."""

import os
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx/tools"))

from wiki import content  # noqa: E402
from wiki.game import font, pages  # noqa: E402
from wiki.game.renderers import mechanics, prose  # noqa: E402

SMALLEST = 28
PAGES = ("General Changes", "Game Mechanics", "Game Mechanics 2", "Breakpoints", "Wereform", "OSkill Wereform",
         "OSkill Wereform 2", "Thresholds")
PIN = (ROOT / "pd2rx/wiki/pin.txt").read_text().strip()
CHECKOUT = Path(os.environ.get("PD2RX_WIKI_CHECKOUT", "C:/Workspaces/pd2rX-wiki"))
HAS_TEXT = CHECKOUT.is_dir() and not subprocess.run(
    ["git", "-C", str(CHECKOUT), "cat-file", "-e", f"{PIN}^{{commit}}"], capture_output=True).returncode


def texts(widgets):
    for node in widgets:
        if node["type"] == "TextBoxWidget":
            yield node["fields"]["style"]["pointSize"], node["fields"]["text"]
        yield from texts(node.get("children", []))


@unittest.skipUnless(HAS_TEXT, "needs the pinned pd2rX-wiki checkout")
class WidthTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        entries = content.load_corrections(ROOT / "pd2rx/wiki/corrections")
        cls.content = content.build(ROOT, entries, CHECKOUT, PIN)[0]
        cls.font = font.load(ROOT)
        cls.pages = [page for page in pages.pages(cls.content, cls.font) if page.target in PAGES]

    def tables(self):
        for page in (page for topic in self.content["topics"] for page in topic["pages"] if page["id"] in PAGES):
            for entry in page["entries"]:
                for block in entry.get("imported", {}).get("blocks", []) + entry["blocks"]:
                    if block["type"] == "table":
                        yield page["id"], block["rows"]

    def test_every_page_is_looked_at(self):
        self.assertEqual(len(self.pages), len(PAGES))

    def test_no_text_of_a_page_or_its_contents_is_shrunk(self):
        small = [(page.target, size, text[:60]) for page in self.pages
                 for size, text in texts([*page.column.children, *pages.contents(self.font, page)])
                 if size < SMALLEST]
        self.assertEqual(small, [], f"{len(small)} texts are too wide for {SMALLEST} points")

    def test_the_font_has_every_character(self):
        missing = {char for page in self.pages for _size, text in texts(page.column.children) for char in text
                   if char != "\n" and ord(char) not in self.font.glyphs}
        self.assertEqual(missing, set())

    def test_no_page_is_deeper_than_one_seen_read_to_the_end(self):
        """Individual Maps, 31,961 pixels, was read to its end in game."""
        self.assertEqual([(page.target, round(page.column.y)) for page in self.pages if page.column.y > 32000], [])

    def test_no_table_cuts_a_word(self):
        cut = []
        for name, rows in self.tables():
            spans = mechanics.widths(self.font, rows)
            cut += [(name, word) for row in rows for cell, span in zip(row, spans)
                    for word in pages.plain(prose.words(cell)).split()
                    if self.font.width(word, prose.CELL_SIZE) > span - 2 * pages.MIN_GAP]
        self.assertEqual(cut, [], f"{len(cut)} words are wider than their column")


if __name__ == "__main__":
    unittest.main()
