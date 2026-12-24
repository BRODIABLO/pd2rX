"""BRODIABLO/Diablo#1517: only the two classes D2R knows may use the summoned skeletons' colour indexes.

D2R turns a monster's `Utrans` into its colour index: 255 becomes 0 or 1 (hostile or not). For those two indexes its
renderer sets the colours of class 363 (necroskeleton) and 364 (necromage) only. It still marks any other monster's
colours as present, leaves their pointers empty, and crashes when it draws the model.
"""
import csv
import unittest
from pathlib import Path

EXCEL = Path(__file__).resolve().parents[2] / "files" / "data" / "global" / "excel"
SKELETON_CLASSES = {363: "necroskeleton", 364: "necromage"}
UNSAFE = {"1", "255"}
COLUMNS = ("Utrans", "Utrans(N)", "Utrans(H)")


def rows(table: str) -> list[dict[str, str]]:
    with open(EXCEL / f"{table}.txt", encoding="latin-1", newline="") as handle:
        return list(csv.DictReader(handle, delimiter="\t"))


def unsafe(row: dict[str, str]) -> bool:
    return any(row[column].strip() in UNSAFE for column in COLUMNS)


class MonsterTint(unittest.TestCase):
    def test_only_the_skeleton_classes_use_the_owner_tint(self) -> None:
        looks = {row["Id"].lower(): row for row in rows("monstats2")}
        monsters = rows("monstats")
        users = {index: row["Id"] for index, row in enumerate(monsters)
                 if row["MonStatsEx"] and unsafe(looks[row["MonStatsEx"].lower()])}
        self.assertEqual(users, SKELETON_CLASSES)

    def test_no_super_unique_uses_the_owner_tint(self) -> None:
        self.assertEqual([row["Superunique"] for row in rows("superuniques") if unsafe(row)], [])


if __name__ == "__main__":
    unittest.main()
