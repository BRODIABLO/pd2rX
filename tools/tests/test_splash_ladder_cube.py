"""The splash ladder's cube upgrade rows (BRODIABLO/Diablo#1360), read from the committed tables."""

import csv
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXCEL = ROOT / "files/data/global/excel"

# Target tier -> the row's inputs; #1357's table
INPUTS = {
    2: ["ggm4,qty=1"],
    3: ["r04g,qty=1", "ggm4,qty=1"],
    4: ["r12g,qty=1", "ggm4,qty=1"],
    5: ["r15g,qty=1", "jew,mag,qty=1", "ggm4,qty=2"],
    6: ["r19g,qty=1", "jew,mag,qty=2", "ggm4,qty=3"],
    7: ["r21g,qty=1", "r05g,qty=1", "jew,mag,qty=3", "ggm4,qty=4"],
    8: ["r23g,qty=1", "r07g,qty=1", "jew,mag,qty=4", "ggm4,qty=5"],
    9: ["r27g,qty=1", "r08g,qty=1", "jew,rar,qty=1", "cm1,mag,qty=1", "ggm4,qty=10"],
}


def table(name):
    with (EXCEL / f"{name}.txt").open(encoding="utf-8", newline="") as handle:
        return list(csv.DictReader(handle, delimiter="\t", quoting=csv.QUOTE_NONE))


class SplashLadderCube(unittest.TestCase):
    def rows(self):
        return [row for row in table("cubemain") if row["op"] == "32"]

    def test_eight_rows_one_per_tier(self):
        rows = self.rows()
        self.assertEqual([int(row["param"]) for row in rows], list(INPUTS))
        for row in rows:
            tier = int(row["param"])
            inputs = [row[f"input {i}"].strip('"') for i in range(1, 8) if row[f"input {i}"]]
            self.assertEqual(inputs, INPUTS[tier], tier)
            self.assertEqual(int(row["numinputs"]), sum(int(i.rsplit("=", 1)[1]) for i in inputs), tier)

    def test_rows_ship_switched_off(self):
        # Without core-rules D2R never matches them, so nothing is consumed; core-rules switches them on
        self.assertEqual({row["enabled"] for row in self.rows()}, {"0"})

    def test_descriptions_name_the_ladder_levels(self):
        header = (ROOT / "plugin/common/splash_ladder.h").read_text(encoding="utf-8")
        ladder = header.split("Tiers[MaxTier + 1] = {", 1)[1].split("};", 1)[0]
        levels = [int(level) for level in re.findall(r"\{\d+, \d+, (\d+)\}", ladder)]
        for row in self.rows():
            self.assertIn(f"(level {levels[int(row['param'])]})", row["description"])

    def test_the_gem_slot_takes_every_perfect_gem_and_nothing_else(self):
        types = {row["Code"]: [row["Equiv1"], row["Equiv2"]] for row in table("itemtypes") if row["Code"]}

        def is_a(code, wanted):
            return code == wanted or any(is_a(parent, wanted) for parent in types.get(code, []) if parent)

        matched = {
            row["name"]
            for row in table("misc")
            if any(row[column] and is_a(row[column], "ggm4") for column in ("type", "type2"))
        }
        gems = ["Amethyst", "Topaz", "Saphire", "Emerald", "Ruby", "Diamond", "Skull"]
        self.assertEqual(matched, {f"Perfect {gem}{stack}" for gem in gems for stack in ("", " Stack")})


if __name__ == "__main__":
    unittest.main()
