"""BRODIABLO/Diablo#2056: Teleport, Hurricane and Armageddon can be cast in all five towns."""
import csv
import unittest
from pathlib import Path

EXCEL = Path(__file__).resolve().parents[2] / "files" / "data" / "global" / "excel"


def rows(table: str, key: str) -> dict[str, dict[str, str]]:
    with open(EXCEL / f"{table}.txt", encoding="latin-1", newline="") as handle:
        return {row[key]: row for row in csv.DictReader(handle, delimiter="\t")}


class TownCasts(unittest.TestCase):
    def test_the_three_skills_can_be_cast_in_town(self) -> None:
        skills = rows("skills", "skill")
        got = {name: skills[name]["InTown"] for name in ("Teleport", "Hurricane", "Armageddon")}
        self.assertEqual(got, {"Teleport": "1", "Hurricane": "1", "Armageddon": "1"})

    def test_all_five_towns_allow_teleport(self) -> None:
        levels = rows("levels", "Name")
        self.assertEqual([levels[f"Act {act} - Town"]["Teleport"] for act in range(1, 6)], ["1"] * 5)


if __name__ == "__main__":
    unittest.main()
