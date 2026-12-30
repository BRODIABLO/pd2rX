"""The stash tab cells that core-ui gives a Quantity line (BRODIABLO/Diablo#1596). D2R prints the line only for a stackable
item, so item_quantity.h names the tab items that are not stackable and whose tooltip is not replaced by a spelldesc 1 text."""
import csv
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class TabCountLines(unittest.TestCase):
    def test_list_matches_misc(self):
        with (ROOT / "files/data/global/excel/misc.txt").open(encoding="latin-1", newline="") as table:
            rows = {r["code"] for r in csv.DictReader(table, delimiter="\t")
                    if r["AdvancedStashStackable"] == "1" and r["stackable"] != "1" and r["spelldesc"] != "1"}
        header = (ROOT / "plugin/core-ui/item_quantity.h").read_text("utf-8")
        listed = re.search(r"UnstackedCells\[\] = \{([^}]*)\}", header).group(1)
        self.assertEqual({code.strip() for code in re.findall(r'"([^"]*)"', listed)}, rows)


if __name__ == "__main__":
    unittest.main()
