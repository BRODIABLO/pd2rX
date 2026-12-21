"""The plugins' ItemStatCostRows (common/pd2_engine.h) is the row count of itemstatcost.txt: the map stack compare reads stats 0..rows-1 (#1326)."""
import re
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]


class ItemStatCostRows(unittest.TestCase):
    def test_noexp_is_an_append_only_character_save_bit(self):
        data_tables.need(self)
        rows = data_tables.rows("itemstatcost")
        source = (ROOT / "plugin/core-rules/skill/noexp.cpp").read_text(encoding="utf-8")
        stat = int(re.search(r"NoExpStat\s*=\s*(\d+)", source).group(1))
        self.assertEqual([i for i, row in enumerate(rows) if row["Stat"] == "pd2r_noexp"], [stat])
        self.assertEqual([row["Stat"] for row in rows if row["*ID"] == str(stat)], ["pd2r_noexp"])
        self.assertEqual((rows[stat]["Saved"], rows[stat]["CSvBits"]), ("1", "1"))

    def test_splash_tier_is_a_pinned_character_save_stat(self):
        """pd2rX's splash ladder (BRODIABLO/Diablo#1358): splash_tier holds 0..9 in 4 saved bits at its pinned ID."""
        data_tables.need(self)
        rows = data_tables.rows("itemstatcost")
        source = (ROOT / "plugin/common/splash_ladder.h").read_text(encoding="utf-8")
        stat = int(re.search(r"TierStat\s*=\s*(\d+)", source).group(1))
        self.assertEqual([i for i, row in enumerate(rows) if row["Stat"] == "splash_tier"], [stat])
        self.assertEqual(rows[stat]["*ID"], str(stat))
        self.assertEqual((rows[stat]["Saved"], rows[stat]["CSvBits"], rows[stat]["Send Bits"]), ("1", "4", "4"))
        self.assertGreaterEqual(2 ** int(rows[stat]["CSvBits"]), 10)

    def test_constant_matches_table(self):
        data_tables.need(self)
        header = (ROOT / "plugin/common/pd2_engine.h").read_text(encoding="utf-8")
        constant = int(re.search(r"ItemStatCostRows\s*=\s*(\d+)", header).group(1))
        self.assertEqual(constant, len(data_tables.rows("itemstatcost")))


if __name__ == "__main__":
    unittest.main()
