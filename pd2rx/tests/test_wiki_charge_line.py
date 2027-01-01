"""The wiki prints the game's charge refill line (BRODIABLO/Diablo#2192)."""

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import item_database as db  # noqa: E402
from wiki.properties import Properties  # noqa: E402


class ChargeRefillLine(unittest.TestCase):
    def test_every_refill_rate_prints_as_the_item_does(self):
        properties = Properties(db.Generator(db.Tables(ROOT)))
        for rate in ("12", "16", "33"):
            with self.subTest(rate):
                self.assertEqual(properties.lines("rep-charge", rate, "", ""),
                                 [f"Replenishes {rate} Charges per 100 Seconds"])


if __name__ == "__main__":
    unittest.main()
