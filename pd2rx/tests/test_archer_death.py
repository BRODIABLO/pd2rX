"""BRODIABLO/Diablo#1530: a dead Skeleton Archer must fall down in HD.

With monstats2 `compositeDeath` 1, the death modes ask the HD model for the monster's own weapon class (`bow`). The
HD model the archer borrows, `sk_archer1`, has Death and Dead only for `hth`, so D2R keeps drawing the archer standing.
"""
import csv
import json
import unittest
from pathlib import Path

DATA = Path(__file__).resolve().parents[2] / "files" / "data"


class ArcherDeath(unittest.TestCase):
    def test_the_archer_dies_with_the_weapon_class_its_model_has(self) -> None:
        models = json.loads((DATA / "hd" / "character" / "monsters.json").read_text(encoding="utf-8-sig"))
        if models["necroarcher"] != "sk_archer1":
            self.skipTest("necroarcher no longer borrows sk_archer1's model: check its death animations")
        with open(DATA / "global" / "excel" / "monstats2.txt", encoding="latin-1", newline="") as handle:
            looks = {row["Id"]: row for row in csv.DictReader(handle, delimiter="\t")}
        self.assertIn(looks["necroarcher"]["compositeDeath"], ("", "0"))


if __name__ == "__main__":
    unittest.main()
