"""Every skilldesc function 13 line names a string; D2R asserts on a blank one (#3141, #3145)."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_skilldesc  # noqa: E402
from tests import data_tables as dt  # noqa: E402

HEAD = "skilldesc|descline1|desctexta1|desctextb1|desccalca1|desccalcb1\n"


class SummonLife(unittest.TestCase):
    def test_the_merge_labels_only_blank_function_13_lines(self):
        t = dt.table(HEAD + "a|13||||\nb|13|own|||\nc|74||||\n")
        pd2_skilldesc.label_summon_life(t)
        self.assertEqual([r[2] for r in t.rows], ["StrSkill42", "own", ""])

    def test_no_built_line_is_blank(self):
        dt.need(self)
        bad = [(r["skilldesc"], k) for r in dt.rows("skilldesc") for k, v in r.items()
               if "line" in k and v == "13" and not r[k.replace("line", "texta")]]
        self.assertEqual(bad, [])


if __name__ == "__main__":
    unittest.main()
