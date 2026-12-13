"""T11 of the Warlock rebalance (#2991): grimoire sockets fit the item type, Warlock mana per level is 9."""
import unittest

from data_tables import need, rows


class WarlockGrimoires(unittest.TestCase):
    def setUp(self):
        need(self)

    def test_sockets_within_itemtype_max(self):
        grim = next(r for r in rows("itemtypes") if r["Code"] == "grim")
        top = max(int(grim[f"MaxSockets{i}"]) for i in (1, 2, 3))
        bases = [r for r in rows("armor") if r.get("type") == "grim"]
        self.assertEqual(len(bases), 15)
        for r in bases:
            self.assertLessEqual(int(r["gemsockets"]), top, r["code"])

    def test_exceptional_and_elite_have_three_sockets(self):
        for r in rows("armor"):
            if r.get("type") == "grim":
                tier = r["code"] in "wa1 wa2 wa3 wa4 wa5".split()
                self.assertEqual(r["gemsockets"], "2" if tier else "3", r["code"])

    def test_mana_per_level(self):
        self.assertEqual([r["ManaPerLevel"] for r in rows("charstats") if r["class"] == "Warlock"], ["9"])


if __name__ == "__main__":
    unittest.main()
