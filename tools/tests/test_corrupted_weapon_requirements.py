"""#3911: an item saves a stat as value + `Save Add` in `Save Bits` bits, and a sum below 0 is saved as the highest number,
not the lowest. A corruption adds its roll to the value the item already has, so the two together must fit. pd2rX removes
the lower requirements roll from weapon corruptions (BRODIABLO/Diablo#2061), PD2R's capped rows for the three unique
weapons included, so no corruption can leave that range."""
import unittest

import data_tables

PROPERTY = "ease"
NAMED = {"Spellsteel", "Pus Spiter", "The Reedeemer"}


class CorruptedWeaponRequirements(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def outcomes(self):
        return [r for r in data_tables.rows("cubemain") if r["op"] == "16" and r["param"] == "414"
                and r["input 1"].strip('"').split(",")[0] in {"weap", "bow", "xbow", "2han", *NAMED}]

    def test_no_weapon_corruption_lowers_requirements(self):
        rows = self.outcomes()
        self.assertGreater(len(rows), 0)
        self.assertEqual([r["description"] for r in rows if r["enabled"] == "1"
                          and PROPERTY in {r[f"mod {n}"] for n in range(1, 6)}], [])

    def test_the_named_rows_stay_as_disabled_rows(self):
        named = [r for r in self.outcomes() if r["input 1"].strip('"').split(",")[0] in NAMED]
        self.assertEqual(len(named), 6)
        self.assertEqual({r["enabled"] for r in named}, {"0"})


if __name__ == "__main__":
    unittest.main()
