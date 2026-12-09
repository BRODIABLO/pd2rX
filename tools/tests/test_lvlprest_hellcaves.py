"""#2964: Def 1092 pointed at a DS1 nobody ships, so startup logged a missing resource."""
import unittest

import data_tables


class HellcavesPresets(unittest.TestCase):
    def test_presets(self):
        data_tables.need(self)
        rows = {r["Def"]: r for r in data_tables.rows("lvlprest")}
        files = ["File1", "File2", "File3", "File4", "File5", "File6"]
        unused = rows["1092"]
        self.assertEqual([unused[c] for c in ["Name", "Scan", "Files", *files]], ["Unused", "0", "0"] + ["0"] * 6)
        for key, name, level, ds1 in (("1127", "Hellcaves", "202", "pd2r25d/hellcaves.ds1"),
                                      ("1128", "HellcaveFortress", "203", "pd2r25d/hellcavefortress.ds1")):
            row = rows[key]
            self.assertEqual([row[c] for c in ("Name", "LevelId", "Scan", "Files", "File1")], [name, level, "1", "1", ds1])


if __name__ == "__main__":
    unittest.main()
