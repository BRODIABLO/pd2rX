"""Runes can't be sold (#1777): core-rules refuses an item of the itemtypes `rune` type (#2012 widens it to PD2's list), so every rune must carry it."""
import csv
import re
import unittest

from data_tables import committed_csv_rows

class RuneSales(unittest.TestCase):
    def test_one_rune_type(self):
        self.assertEqual([r["Code"] for r in committed_csv_rows("itemtypes", encoding="utf-8", quoting=csv.QUOTE_NONE) if r["Code"] == "rune"], ["rune"])

    def test_every_rune_has_the_rune_type(self):
        runes = [r for r in committed_csv_rows("misc", encoding="utf-8", quoting=csv.QUOTE_NONE) if re.fullmatch(r"r\d\d", r["code"] or "")]
        self.assertEqual(len(runes), 33)
        self.assertEqual([r["code"] for r in runes if r["type"] != "rune"], [])


if __name__ == "__main__":
    unittest.main()
