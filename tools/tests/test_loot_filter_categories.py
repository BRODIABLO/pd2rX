"""Every item code of the loot filter's category data exists in pd2rX's tables (BRODIABLO/Diablo#2095)."""

import csv
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "companions" / "config" / "loot-filter-categories.json"


def table_codes():
    codes = set()
    for name in ("armor", "weapons", "misc"):
        path = ROOT / "files" / "data" / "global" / "excel" / f"{name}.txt"
        with path.open(encoding="latin-1", newline="") as table:
            rows = csv.DictReader(table, delimiter="\t", quoting=csv.QUOTE_NONE)
            codes.update(row["code"].strip() for row in rows if row.get("code"))
    return codes


def data_codes(data):
    for category in data["categories"]:
        for group in category["groups"]:
            named = group["conditions"].get("code", [])
            for code in [named] if isinstance(named, str) else named:
                yield group["id"], code
            for code in group["items"]:
                yield group["id"], code


class TestLootFilterCategories(unittest.TestCase):
    def test_every_item_code_is_in_the_tables(self):
        data = json.loads(DATA.read_text(encoding="utf-8"))
        codes = table_codes()
        used = list(data_codes(data))
        self.assertGreater(len(used), 500)
        self.assertEqual([], sorted({f"{group}: {code}" for group, code in used if code not in codes}))


if __name__ == "__main__":
    unittest.main()
