"""Mind Blast stacks through its own state without joining the martial arts charge list (#2851)."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from tests import data_tables as dt  # noqa: E402


class MindBlastState(unittest.TestCase):
    def test_stack_state_stays_out_of_progressive_callbacks(self):
        dt.need(self)
        mind_blast = next(row for row in dt.rows("skills") if row["skill"] == "Mind Blast")
        state = next(row for row in dt.rows("states") if row["state"] == "progressive_mindblast")
        self.assertEqual(mind_blast["aurastate"], state["state"])
        self.assertEqual(mind_blast["aurastat1"], state["stat"])
        self.assertEqual((state["pgsv"], state["setfunc"], state["remfunc"]), ("", "", ""))
