"""The rows a new shard rare takes its corruption bonus from (BRODIABLO/Diablo#2086, docs/pd2/shard-rare-bonus.md): every
"destroyed (rare)" row a rare can match rolls from 250, and the rows after it reach 1000, so no roll is without a bonus."""
import csv
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CUBE = ROOT / "files/data/global/excel/cubemain.txt"
WHITE = {"nor", "hiq", "low"}


def rows():
    with CUBE.open(encoding="utf-8", newline="") as f:
        return [r for r in csv.DictReader(f, delimiter="\t")
                if r["enabled"] == "1" and r["op"] == "16" and r["input 2"].startswith("wss,")]


class ShardRareBonus(unittest.TestCase):
    def test_only_gear_makes_a_rare(self):
        made = [r for r in rows() if r["output"].startswith("usetype,rar")]
        self.assertTrue(made)
        for r in made:
            self.assertNotIn(r["input 1"].split(",")[0], ("t1me", "t2me", "t3me", "t4me", "map"))
            self.assertEqual((r["mod 1"], r["mod 2"], r["mod 3"]), ("corrupt", "corruptnum", ""), r["description"])

    def test_every_roll_of_a_rare_has_a_bonus(self):
        # the cube types of one item -> whether its rows add sockets when it has none
        gear = {"weap": True, "tors": True, "helm": True, "shld": True, "misl": True,
                "boot": False, "glov": False, "belt": False, "ring": False, "amul": False}
        for kind, sockets in gear.items():
            types = {kind, "rin" if kind == "ring" else kind} | ({"armo"} if kind in ("tors", "helm", "shld", "boot", "glov", "belt") else set())
            for state in ("nos", "sock") if sockets else ("nos",):
                with self.subTest(kind=kind, state=state):
                    floor, top, added = None, None, False
                    for r in rows():
                        first, *rest = r["input 1"].split(",")
                        if first not in types or "eth" in rest or WHITE & set(rest) or not set(rest) <= {state, "rar", "qty=1"}:
                            continue
                        if r["output"].startswith("usetype,rar"):
                            self.assertIn(floor, (None, int(r["value"])))
                            floor = top = int(r["value"])
                        elif floor is not None and int(r["value"]) > top:
                            top = int(r["value"])
                            added = added or "sock" in (r["mod 1"], r["mod 2"], r["mod 3"])
                    self.assertEqual((floor, top, added), (250, 1000, sockets and state == "nos"))

    def test_every_plugin_that_gives_the_bonus_binds_the_rows(self):
        # the rows are one copy per DLL: without Bind, Give finds none and the rare gets only the mark
        users = set()
        for plugin in (p for p in (ROOT / "plugin").glob("core-*") if p.is_dir()):
            text = "".join(f.read_text(encoding="utf-8") for f in plugin.rglob("*.cpp"))
            if '"rare_bonus.h"' in text:
                users.add(plugin.name)
                self.assertIn("cuberecipes::Bind(context)", text, plugin.name)
        self.assertEqual(users, {"core-rules", "core-ui"})


if __name__ == "__main__":
    unittest.main()
