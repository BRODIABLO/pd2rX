"""core-rules' srvdo 112 looks its curses up by name (#2003): a renamed or dropped row would leave the knights silent.
D2R's srvdo 30 then fills the curse from the row (BRODIABLO/Diablo#1574), so the cells it reads must be PD2's."""
import re
import unittest
from pathlib import Path

import data_tables

SOURCE = Path(__file__).resolve().parents[2] / "plugin" / "core-rules" / "skill" / "monster_curse.cpp"
RESISTS = {"fireresist", "lightresist", "coldresist", "poisonresist"}
# PD2's srvdo 112 sets these stats per curse
STATS = {
    "MonAmplifyDamage": {"damageresist"},
    "MonWeaken": {"damagepercent"},
    "MonLowerRes": RESISTS,
    "MonDecrepify": {"velocitypercent", "item_fastercastrate", "attackrate", "item_leap_speed", "damageresist"},
}


class MonsterCurseList(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.names = re.findall(r'"(\w+)"', re.search(r"Curses\[\] = \{([^}]*)\};", SOURCE.read_text(encoding="utf-8")).group(1))
        self.rows = {r["skill"]: r for r in data_tables.rows("skills")}

    def test_names_are_curse_rows(self):
        self.assertEqual(self.names, list(STATS))
        for name in self.names:
            self.assertIn(name, self.rows)
            self.assertTrue(self.rows[name]["auratargetstate"], name)
            self.assertTrue(self.rows[name]["aurastat1"], name)

    def test_rows_give_pd2_fill(self):
        """Radius, length and stats come from the row; aurafilter 3 is the area mask srvdo 112 uses; PD2 has no events."""
        rate = {r["Stat"] for r in data_tables.rows("itemstatcost") if r["UpdateAnimRate"] == "1"}
        for name in self.names:
            row = self.rows[name]
            stats = {row[f"aurastat{i}"] for i in range(1, 7)} - {""}
            self.assertEqual(stats, STATS[name], name)
            self.assertEqual(row["aurafilter"], "3", name)
            self.assertTrue(row["auralencalc"] and row["aurarangecalc"], name)
            self.assertFalse(any(row[f"auraevent{i}"] for i in range(1, 4)), name)
            # srvdo 30 sets the context's animation rate flag from the stats; PD2 sets it for decrepify alone
            self.assertEqual(bool(stats & rate), name == "MonDecrepify", name)


if __name__ == "__main__":
    unittest.main()
