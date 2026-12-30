"""The varied monster, bow, crossbow and Necromancer sounds (BRODIABLO/Diablo#1871): every listed file is there at the
ticket's count, every new row sits in one contiguous group that a sound name redirects to, and each skeleton mage has
its element's cast sound."""
import csv
import re
import tomllib
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
REGISTER = ROOT / "pd2rx/customizations/enhanced-sounds-monsters.toml"
EXCEL = ROOT / "files/data/global/excel"
SFX = "files/data/hd/global/sfx/"
COUNTS = {
    "fallen attack": 54, "fallen death": 29, "fallen flee": 35, "fallen hit": 57, "fallen neutral": 60, "fallen warcry": 56,
    "fallenshaman attack": 25, "fallenshaman death": 10, "fallenshaman hit": 14, "fallenshaman neutral": 16,
    "fallenshaman resurrect": 10, "fallenshaman resurrect cast": 5, "goatman attack": 65, "goatman death": 51,
    "goatman hit": 46, "goatman neutral": 95, "monster fireball": 5, "skeleton cast cold": 23, "skeleton cast fire": 44,
    "skeleton cast lightning": 35, "skeleton cast poison": 29, "skeleton death": 44, "skeleton hit": 46,
    "skeleton neutral": 52, "skeleton walk": 26, "zombie attack": 42, "zombie death": 33, "zombie hit": 30,
    "zombie neutral": 47, "zombie raise": 15, "zombie unique neutral": 14, "monster poisonbolt": 24,
    "necromancer corpseexp": 7, "necromancer poisonnova": 18, "skeleton raise": 17, "weapon bow": 21,
    "weapon bow draw": 8, "weapon xbow": 20,
}
# HD rows that D2R's own animation files name directly (skeleton1 and the mages' timelines, Radament's state machine)
DIRECT = ("skeleton_walk_hd1", "skeleton_cast_cold_hd1", "skeleton_cast_lightning_hd1", "skeleton_cast_poison_hd1",
          "fallenshaman_resurrect_hd")
ELEMENTS = {"fire": "fire", "cold": "cold", "ltng": "lightning", "pois": "poison"}


def table(name: str) -> list[dict[str, str]]:
    with (EXCEL / f"{name}.txt").open(encoding="latin-1", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def register() -> list[dict]:
    return tomllib.loads(REGISTER.read_text("utf-8"))["change"]


class MonsterSoundTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.files = [e for e in register() if e["file"].startswith(SFX)]

    def test_every_listed_sound_is_a_16_bit_flac_at_the_ticket_counts(self):
        counts = Counter(re.fullmatch(r"The Sounds of Variation (.+) sound, from BKVince\.", e["why"])[1]
                         for e in self.files)
        self.assertEqual(dict(counts), COUNTS)
        for entry in self.files:
            data = (ROOT / entry["file"]).read_bytes()
            with self.subTest(file=entry["file"]):
                self.assertEqual(data[:4], b"fLaC")
                # STREAMINFO: 20 bits of rate, 3 of channels, 5 of sample size
                self.assertEqual((int.from_bytes(data[18:26], "big") >> 36 & 31) + 1, 16)

    def test_every_listed_sound_plays_from_a_group_that_a_name_redirects_to(self):
        rows = table("sounds")
        index = {r["Sound"]: i for i, r in enumerate(rows)}
        heads = {r["Redirect"] for r in rows if r["Redirect"].endswith("_sov")}
        self.assertEqual(len(heads), len(COUNTS))
        grouped, played = set(), set()
        for head in heads:
            start = index[head]
            members = rows[start:start + int(rows[start]["Group Size"])]
            with self.subTest(group=head):
                self.assertTrue(all(r["Sound"].endswith("_sov") for r in members))
                self.assertEqual([r["Group Size"] for r in members[1:]], ["0"] * (len(members) - 1))
                self.assertEqual({r["Group Weight"] for r in members}, {"0"})
            grouped.update(r["Sound"] for r in members)
            played.update(SFX + r["FileName"].replace("\\", "/").lower() for r in members)
        self.assertEqual(grouped, {r["Sound"] for r in rows if r["Sound"].endswith("_sov")})
        self.assertEqual({e["file"] for e in self.files} - played, set())

    def test_a_sound_that_an_animation_names_directly_plays_from_the_new_group(self):
        rows = {r["Sound"]: r for r in table("sounds")}
        for name in DIRECT:
            with self.subTest(sound=name):
                self.assertEqual(rows[name]["Redirect"], f"{name}_sov")

    def test_a_goatman_has_its_idle_sound(self):
        profile = {r["Id"]: r for r in table("monsounds")}["goatman"]
        self.assertEqual((profile["Neutral"], profile["NeuTime"]), ("goatman_neutral_1", "600"))

    def test_each_skeleton_mage_casts_with_its_element(self):
        profiles = {r["Id"]: r for r in table("monsounds")}
        for element, word in ELEMENTS.items():
            profile = profiles[f"sk_mage_{element}"]
            self.assertEqual((profile["Weapon1"], profile["Weapon2"]), (f"skeleton_cast_{word}",) * 2)
        mages = [r for r in table("monstats") if r["MonSound"].startswith("sk_mage")]
        self.assertGreater(len(mages), 40)
        for row in mages:
            with self.subTest(monster=row["Id"]):
                want = f"sk_mage_{row['El1Type']}" if row["El1Type"] in ELEMENTS else "sk_mage"
                self.assertEqual((row["MonSound"], row["UMonSound"]), (want, want))


if __name__ == "__main__":
    unittest.main()
