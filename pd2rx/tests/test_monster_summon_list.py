"""BRODIABLO/Diablo#1532: the monster skills on server function 49 that core-rules' target list rule names."""
import csv
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXCEL = ROOT / "files" / "data" / "global" / "excel"
RULE = ROOT / "plugin" / "core-rules" / "skill" / "monster_summon_list.cpp"


def rows(table: str) -> list[dict[str, str]]:
    with open(EXCEL / f"{table}.txt", encoding="latin-1", newline="") as handle:
        return list(csv.DictReader(handle, delimiter="\t"))


class MonsterSummonList(unittest.TestCase):
    def test_the_rule_names_every_monster_skill_on_function_49(self) -> None:
        cast = {row[f"Skill{slot}"] for row in rows("monstats") for slot in range(1, 9)}
        skills = {row["skill"]: row["*Id"] for row in rows("skills") if row["srvdofunc"] == "49" and row["skill"] in cast}
        self.assertEqual(skills, {"SummonVoidling": "563", "SummonVoidlingUniqueMap": "656", "SummonViperUniqueMap": "658"})
        text = RULE.read_text(encoding="utf-8")
        for name, number in skills.items():
            self.assertRegex(text, rf"{name} \({number}\b")


if __name__ == "__main__":
    unittest.main()
