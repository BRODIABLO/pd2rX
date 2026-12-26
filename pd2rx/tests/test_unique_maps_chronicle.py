"""Unique maps are not eligible for Chronicle (BRODIABLO/Diablo#1740).

Every uniqueitems row on a map base sets disableChronicle, so a map added later fails here until it does too.
Run: python -m unittest discover pd2rx/tests
"""

import csv
import unittest
from pathlib import Path

EXCEL = Path(__file__).resolve().parents[2] / "files/data/global/excel"


def rows(table):
    with (EXCEL / f"{table}.txt").open(encoding="latin-1", newline="") as stream:
        return list(csv.DictReader(stream, delimiter="\t", quoting=csv.QUOTE_NONE))


def map_bases():
    """Item codes whose type, or a type it derives from, is one of itemtypes' map types."""
    types = {r["Code"]: r for r in rows("itemtypes") if r["Code"]}

    def is_map(code, seen):
        if code not in types or code in seen:
            return False
        seen.add(code)
        row = types[code]
        return "Map" in row["ItemType"] or is_map(row["Equiv1"], seen) or is_map(row["Equiv2"], seen)

    return {r["code"] for r in rows("misc") if is_map(r["type"], set()) or is_map(r["type2"], set())}


class UniqueMapsChronicle(unittest.TestCase):
    def test_no_unique_map_is_eligible_for_chronicle(self):
        bases = map_bases()
        maps = [r for r in rows("uniqueitems") if r["code"] in bases]
        self.assertGreaterEqual(len(maps), 8, "the map bases were not found")
        self.assertEqual([r["index"] for r in maps if r["disableChronicle"] != "1"], [])


if __name__ == "__main__":
    unittest.main()
