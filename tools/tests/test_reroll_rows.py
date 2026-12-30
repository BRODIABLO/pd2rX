"""The Demonic Cube reroll keeps a recipe's requirement, indestructible and shiny stats by difference with a fresh item of
the same row (plugin/common/cube_reroll.h, BRODIABLO/Diablo#1492). That is exact only while no row rolls them."""
import unittest

import data_tables

STATS = {"ease": "item_req_percent", "shiny-appearance": "item_shiny_appearance"}


class RerollRows(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_the_kept_stats_have_these_ids(self):
        ids = {row["Stat"]: i for i, row in enumerate(data_tables.rows("itemstatcost"))}
        for stat, number in {"armorclass": 31, "durability": 72, "maxdurability": 73, "item_req_percent": 91,
                             "item_indesctructible": 152, "item_shiny_appearance": 396}.items():
            self.assertEqual(ids[stat], number, stat)

    def test_each_property_writes_only_its_stat(self):
        properties = {row["code"]: row for row in data_tables.rows("properties")}
        for code, stat in STATS.items():
            self.assertEqual((properties[code]["func1"], properties[code]["stat1"], properties[code]["func2"]), ("1", stat, ""))
        self.assertEqual(properties["indestruct"]["func1"], "20")

    def test_no_unique_or_set_row_rolls_a_kept_stat(self):
        seen = 0
        for table, count in (("uniqueitems", 12), ("setitems", 9)):
            for row in data_tables.rows(table):
                for i in range(1, count + 1):
                    if row.get(f"prop{i}") in (*STATS, "indestruct"):
                        seen += 1
                        self.assertEqual(row[f"min{i}"], row[f"max{i}"], row["index"])
        self.assertGreater(seen, 40)


if __name__ == "__main__":
    unittest.main()
