"""The Enhanced Effects sounds (BRODIABLO/Diablo#1869): every registered file is there, as FLAC, at the ticket's counts."""
import re
import tomllib
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
REGISTER = ROOT / "pd2rx/customizations/enhanced-sounds-hero-weapon.toml"
COUNTS = {
    "amazon-death": 3, "amazon-gethit": 5, "assassin-death": 7, "assassin-gethit": 11, "barbarian-death": 1,
    "barbarian-gethit": 12, "druid-death": 3, "druid-gethit": 2, "necromancer-death": 3, "necromancer-gethit": 5,
    "paladin-death": 1, "paladin-gethit": 12, "sorceress-death": 2, "sorceress-gethit": 10, "impact-blade-swing": 6,
    "impact-blade-thrust": 5, "impact-block-arrow": 6, "impact-block-blade": 3, "impact-blunt": 6, "impact-claw": 4,
    "weapon-onehandswinglarge": 6, "weapon-onehandswingsmall": 6,
}


class EnhancedSoundTests(unittest.TestCase):
    def test_every_listed_sound_is_a_flac(self):
        changes = tomllib.loads(REGISTER.read_text("utf-8"))["change"]
        entries = [e for e in changes if e["file"].endswith(".flac")]
        counts: dict[str, int] = {}
        for entry in entries:
            group = re.fullmatch(r"enhanced-sound-(.+)-\d+", entry["id"])[1]
            counts[group] = counts.get(group, 0) + 1
            path = ROOT / entry["file"]
            with self.subTest(file=entry["file"]):
                self.assertTrue(path.is_file())
                self.assertEqual(path.read_bytes()[:4], b"fLaC")
        self.assertEqual(counts, COUNTS)


if __name__ == "__main__":
    unittest.main()
