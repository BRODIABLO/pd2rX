"""Tests for pd2rx/tools/check_customizations.py on a throwaway git repo. Run: python -m unittest discover pd2rx/tests"""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import check_customizations as cc  # noqa: E402

RUNES = "files/data/global/excel/runes.txt"
STRINGS = "files/data/local/lng/strings/item-runes.json"
ROW_ENTRY = """
[[change]]
id = "zod-level"
kind = "row"
file = "files/data/global/excel/runes.txt"
key = { Name = "r33" }
cells = { level = "50" }
"""


def table(*rows: str) -> bytes:
    return ("Name\tlevel\r\n" + "".join(f"{r}\r\n" for r in rows)).encode()


class CheckCustomizations(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.repo = Path(self.tmp.name)
        self.git("init", "-q")
        self.git("config", "user.email", "t@t")
        self.git("config", "user.name", "t")
        self.write(RUNES, table("r01\t1", "r33\t69"))
        self.write(STRINGS, b'[{"id": 1, "Key": "r01"}]')
        self.commit_tag("v1")

    def tearDown(self):
        self.tmp.cleanup()

    def git(self, *args):
        subprocess.run(["git", "-C", str(self.repo), *args], check=True, capture_output=True)

    def write(self, path, data: bytes):
        (self.repo / path).parent.mkdir(parents=True, exist_ok=True)
        (self.repo / path).write_bytes(data)

    def commit_tag(self, tag=None):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", tag or "change")
        if tag:
            self.git("tag", tag)

    def run_check(self, entries="", sync=None):
        register = self.repo / "register.toml"
        register.write_text('upstream = "v1"\n' + entries, encoding="utf-8")
        return cc.run(self.repo, register, sync)

    def test_clean_tree_passes(self):
        self.assertEqual(self.run_check().code, 0)

    def test_customization_in_place_passes(self):
        self.write(RUNES, table("r01\t1", "r33\t50"))
        self.assertEqual(self.run_check(ROW_ENTRY).code, 0)

    def test_lost_customization_fails(self):
        report = self.run_check(ROW_ENTRY)  # tree still has PD2R's 69
        self.assertEqual(report.code, 1)
        self.assertIn("register says '50'", report.fails[0])

    def test_missing_row_fails(self):
        self.write(RUNES, table("r01\t1", "r01\t1"))
        self.assertIn("0 rows match", self.run_check(ROW_ENTRY).fails[0])

    def test_added_numbered_row_fails(self):
        self.write(RUNES, table("r01\t1", "r33\t69", "r99\t1"))
        self.assertIn("adds or removes no numbered rows", self.run_check().fails[0])

    def test_added_string_id_fails(self):
        self.write(STRINGS, b'[{"id": 1, "Key": "r01"}, {"id": 90000, "Key": "new"}]')
        self.assertIn("90000", self.run_check().fails[0])

    def test_upstream_touched_row_needs_review(self):
        self.write(RUNES, table("r01\t1", "r33\t70"))  # PD2R v2 changes the Zod row
        self.commit_tag("v2")
        self.write(RUNES, table("r01\t1", "r33\t50"))  # pd2rX's change re-applied after the merge
        report = self.run_check(ROW_ENTRY, sync="v2")
        self.assertEqual(report.code, 2)
        self.assertIn("PD2R changed", report.needs[0])

    def test_upstream_untouched_row_passes_sync(self):
        self.write(RUNES, table("r01\t2", "r33\t69"))  # PD2R v2 changes another row only
        self.commit_tag("v2")
        self.write(RUNES, table("r01\t2", "r33\t50"))
        self.assertEqual(self.run_check(ROW_ENTRY, sync="v2").code, 0)

    def test_file_entry(self):
        self.write("mod.json", b'{"name": "pd2rX"}')
        entry = '[[change]]\nid = "m"\nkind = "file"\nfile = "mod.json"\ncontains = [\'"name": "pd2rX"\']\n'
        self.assertEqual(self.run_check(entry).code, 0)
        self.write("mod.json", b'{"name": "PD2Resurrected"}')
        self.assertEqual(self.run_check(entry).code, 1)

    def test_file_entry_excludes(self):
        self.write("release.toml", b'folder = "pd2rX"\npaths = ["pd2rX.mpq/a/"]\n')
        entry = '[[change]]\nid = "r"\nkind = "file"\nfile = "release.toml"\nexcludes = ["PD2Resurrected"]\n'
        self.assertEqual(self.run_check(entry).code, 0)
        self.write("release.toml", b'folder = "pd2rX"\npaths = ["pd2rX.mpq/a/", "PD2Resurrected.mpq/b/"]\n')
        report = self.run_check(entry)
        self.assertEqual(report.code, 1)
        self.assertIn("PD2Resurrected", report.fails[0])


if __name__ == "__main__":
    unittest.main()
