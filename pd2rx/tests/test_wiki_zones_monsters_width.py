"""No table or label of the World pages is shrunk in game (BRODIABLO/Diablo#2076).

The in-game renderer makes a text smaller until it fits its room, and below 28 points it is hard to read at
720p. A grid stays at 28 points while the sum of its columns' longest cells fits the page."""

import os
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx/tools"))

from wiki import content  # noqa: E402
from wiki.game import font, pages  # noqa: E402
from wiki.game.renderers import prose  # noqa: E402

SMALLEST = 28
PAGES = ("Zones", "Maps", "Individual Maps", "Monsters", "Pinnacle Bosses", "Mercenaries")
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

    def test_every_page_is_looked_at(self):
        self.assertEqual(len(self.pages), len(PAGES))

    def test_no_text_of_a_page_or_its_contents_is_shrunk(self):
        small = [(page.target, size, text[:60]) for page in self.pages
                 for size, text in texts([*page.column.children, *pages.contents(self.font, page)])
                 if size < SMALLEST]
        self.assertEqual(small, [], f"{len(small)} texts are too wide for {SMALLEST} points")

    def test_no_name_of_a_wide_table_wraps(self):
        """A wrapped zone name leaves a lone digit on its second line."""
        column = next(page.column for page in self.pages if page.target == "Zones")
        block = next(b for topic in self.content["topics"] for page in topic["pages"] if page["id"] == "Zones"
                     for entry in page["entries"] for b in entry["blocks"]
                     if b["type"] == "table" and "Phys" in b["rows"][0])
        written = [text for _size, text in texts(column.children)]
        self.assertEqual([row[0] for row in block["rows"] if pages.plain(row[0]) not in written], [])

    def test_no_table_cuts_a_word(self):
        cut = []
        for page in (page for topic in self.content["topics"] for page in topic["pages"] if page["id"] in PAGES):
            for block in (block for entry in page["entries"] for block in entry["blocks"] if block["type"] == "table"):
                spans = prose.widths(self.font, block["rows"])
                cut += [(page["id"], word) for row in block["rows"] for cell, span in zip(row, spans)
                        for word in pages.plain(prose.words(cell)).split()
                        if self.font.width(word, prose.CELL_SIZE) > span - 2 * pages.MIN_GAP]
        self.assertEqual(cut, [])


if __name__ == "__main__":
    unittest.main()
