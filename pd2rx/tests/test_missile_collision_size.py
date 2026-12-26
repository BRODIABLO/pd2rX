"""D2R's collision map knows sizes 0-3; creating a missile with a larger Size asserts (BRODIABLO/Diablo#1849)."""
import unittest
from pathlib import Path

MISSILES = Path(__file__).resolve().parents[2] / "files/data/global/excel/missiles.txt"
NUM_COLLISION_SIZES = 4  # D2Common Collisn.cpp:1411 asserts nSize < NUM_COLLISION_SIZES


class MissileCollisionSize(unittest.TestCase):
    def test_every_missile_size_is_one_the_engine_accepts(self):
        lines = MISSILES.read_text(encoding="latin-1").split("\n")
        head = lines[0].rstrip("\r").split("\t")
        rows = [dict(zip(head, line.rstrip("\r").split("\t"))) for line in lines[1:] if line.strip()]
        self.assertGreater(len(rows), 1000)
        bad = {r["Missile"]: r["Size"] for r in rows if not 0 <= int(r["Size"] or 0) < NUM_COLLISION_SIZES}
        self.assertEqual(bad, {})


if __name__ == "__main__":
    unittest.main()
