"""The keyed rune downgrade rows (BRODIABLO/Diablo#1553), read from the committed cubemain."""

import csv
import unittest
from pathlib import Path

EXCEL = Path(__file__).resolve().parents[2] / "files/data/global/excel"


def rows():
    with (EXCEL / "cubemain.txt").open(encoding="cp1252", newline="") as handle:
        return list(csv.DictReader(handle, delimiter="\t", quoting=csv.QUOTE_NONE))


def inputs(row):
    return [row[f"input {i}"].strip('"') for i in range(1, 8) if row[f"input {i}"]]


def is_keyed_rune(row, quantities):
    given = inputs(row)
    return (
        row["enabled"] == "1"
        and len(given) == 2
        and given[0] == "key,qty=1"
        and given[1].startswith("r")
        and given[1][1:3].isdigit()
        and int(given[1].rsplit("=", 1)[1]) in quantities
    )


class RuneDowngradeCube(unittest.TestCase):
    def downgrades(self):
        return [(at, row) for at, row in enumerate(rows()) if is_keyed_rune(row, {1})]

    def test_one_row_per_rune_from_eld_to_ber(self):
        found = [(inputs(row)[1], row["output"].strip('"'), row["output b"], row["numinputs"]) for _, row in self.downgrades()]
        expected = [(f"r{n:02d},qty=1", f"r{n - 1:02d},qty=3", "", "2") for n in range(2, 22)]
        # Um and up give one rune. No row for Jah, Cham or Zod (r31 to r33)
        expected += [(f"r{n:02d},qty=1", f"r{n - 1:02d}", "", "2") for n in range(22, 31)]
        self.assertEqual(found, expected)

    def test_every_downgrade_follows_every_upgrade(self):
        # The first matching row wins, so a stack big enough to upgrade upgrades
        upgrades = [at for at, row in enumerate(rows()) if is_keyed_rune(row, {2, 3})]
        self.assertTrue(upgrades)
        self.assertLess(max(upgrades), min(at for at, _ in self.downgrades()))


if __name__ == "__main__":
    unittest.main()
