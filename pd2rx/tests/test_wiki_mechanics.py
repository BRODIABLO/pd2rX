import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import content  # noqa: E402
from wiki.topics import mechanics  # noqa: E402


class MechanicsTopic(unittest.TestCase):
    def test_general_changes_reads_hell_density(self):
        topic = mechanics.build(content.Context(ROOT, [], None, None))
        page = next(p for p in topic["pages"] if p["id"] == "General Changes")
        rows = page["entries"][0]["blocks"][0]["rows"]
        self.assertEqual([r[0] for r in rows[1:]], list(mechanics.ZONES))
        self.assertTrue(all(r[1].isdigit() for r in rows[1:]))

    def test_no_pages_without_the_tables(self):
        with tempfile.TemporaryDirectory() as tree:
            excel = Path(tree) / "files/data/global/excel"
            excel.mkdir(parents=True)
            context = content.Context(ROOT, [], None, None)
            context.gen.tables.root = Path(tree)
            self.assertEqual(mechanics.build(context)["pages"], [])


if __name__ == "__main__":
    unittest.main()
