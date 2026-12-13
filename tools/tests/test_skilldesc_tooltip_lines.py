"""D2R tooltip labels and the post-rewrite repairs (#3241)."""
import re
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_skilldesc  # noqa: E402
from tests import data_tables as dt  # noqa: E402


class TooltipLines(unittest.TestCase):
    def test_repairs_keep_calculations_and_populated_labels(self):
        for prefix, slot in (("desc", 6), ("dsc2", 2), ("dsc3", 7)):
            with self.subTest(prefix=prefix):
                head = "skilldesc|" + "|".join(f"{prefix}{part}{slot}" for part in
                                             ("line", "texta", "textb", "calca", "calcb")) + "\n"
                t = dt.table(head + "raise skeleton|34||suffix|own-min|own-max\n"
                             "other|34|own-label|suffix|a|b\n"
                             "dopplezonnew|76||skill-name|calc|\n"
                             "populated|76|synergy|skill-name|calc|\n"
                             "other|76||skill-name|calc|\n")
                expected = [r[:] for r in t.rows]
                expected[0][2] = "StrSkill4"
                if prefix == "dsc3":
                    expected[2][1] = ""
                pd2_skilldesc.repair_tooltip_lines(t)
                self.assertEqual(t.rows, expected)
                pd2_skilldesc.repair_tooltip_lines(t)
                self.assertEqual(t.rows, expected)

    def test_populated_decoy_synergy_is_preserved(self):
        t = dt.table("skilldesc|dsc3line7|dsc3texta7|dsc3textb7|dsc3calca7|dsc3calcb7\n"
                     "dopplezonnew|76|own-label|skill-name|calc|\n")
        before = [r[:] for r in t.rows]
        pd2_skilldesc.repair_tooltip_lines(t)
        self.assertEqual(t.rows, before)

    def test_committed_damage_lines_and_primary_keys(self):
        rows = dt.committed_rows("skilldesc")
        by_name = {r["skilldesc"]: r for r in rows}
        skeleton = by_name["raise skeleton"]
        self.assertEqual((skeleton["descline6"], skeleton["desctexta6"]), ("34", "StrSkill4"))
        self.assertEqual((skeleton["desccalca6"], skeleton["desccalcb6"]), ("", ""))
        decoy = by_name["dopplezonnew"]
        self.assertEqual(decoy["dsc3line7"], "")
        self.assertEqual(tuple(decoy[k] for k in ("descline6", "desctexta6", "desccalca6", "desccalcb6")),
                         ("75", "StrSkill4", "pnma", "pxma"))
        bad = [(r["skilldesc"], k, v) for r in rows for k, v in r.items()
               if re.fullmatch(r"(?:desc|dsc2|dsc3)line\d+", k) and v not in ("", "0")
               and not r[k.replace("line", "texta")]]
        self.assertEqual(bad, [])


if __name__ == "__main__":
    unittest.main()
