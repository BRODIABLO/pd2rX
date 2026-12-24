"""BRODIABLO/Diablo#970: the monster ids in core-rules' Hydra end overlay rule name the rows and overlays it relies on."""
import csv
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXCEL = ROOT / "files" / "data" / "global" / "excel"
HEADER = ROOT / "plugin" / "core-rules" / "skill" / "monster_aura.h"


def rows(table: str) -> list[dict[str, str]]:
    with open(EXCEL / f"{table}.txt", encoding="latin-1", newline="") as handle:
        return [row for row in csv.DictReader(handle, delimiter="\t") if next(iter(row.values())) != "Expansion"]


def constant(name: str) -> int:
    match = re.search(rf"constexpr int32_t {name} = (\d+);", HEADER.read_text(encoding="utf-8"))
    if match is None:
        raise AssertionError(f"{name} is not in {HEADER.name}")
    return int(match.group(1))


class HydraEndOverlay(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.monsters = rows("monstats")
        cls.stock, cls.summon, cls.heads = constant("Hydra1"), constant("MonHydra1"), constant("HydraHeads")

    def test_ids_name_the_hydra_heads(self) -> None:
        names = [row["Id"] for row in self.monsters]
        self.assertEqual(names[self.stock:self.stock + self.heads], ["hydra1", "hydra2", "hydra3"])
        self.assertEqual(names[self.summon:self.summon + self.heads], ["monhydra1", "monhydra2", "monhydra3"])

    def test_every_monster_with_a_hydra_base_is_known(self) -> None:
        bases = {"hydra1", "hydra2", "hydra3"}
        users = [i for i, row in enumerate(self.monsters) if row["BaseId"].lower() in bases]
        known = [*range(self.stock, self.stock + self.heads), *range(self.summon, self.summon + self.heads)]
        self.assertEqual(users, known)

    def test_overlay_is_class_minus_173(self) -> None:
        overlays = [row["overlay"] for row in rows("overlay")]
        self.assertEqual(overlays[self.stock - 173:self.stock - 173 + self.heads], ["hydra_end1", "hydra_end2", "hydra_end3"])


if __name__ == "__main__":
    unittest.main()
