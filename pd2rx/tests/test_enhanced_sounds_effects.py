"""The D2Pack skill, hit and menu sounds and the Colossal Ancients' Madawc's Eye of Zeus (BRODIABLO/Diablo#1873)."""
import csv
import tomllib
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
REGISTER = ROOT / "pd2rx/customizations/enhanced-sounds-effects.toml"
EXCEL = ROOT / "files/data/global/excel"
NEW = "colossal_thunderstorm_d2p"


def table(name, key):
    with (EXCEL / name).open(encoding="latin-1", newline="") as f:
        return {r[key]: r for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE)}


class EffectSoundTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.sounds = table("sounds.txt", "Sound")
        cls.skills = table("skills.txt", "skill")

    def test_every_registered_sound_is_a_16_bit_flac(self):
        files = [e["file"] for e in tomllib.loads(REGISTER.read_text("utf-8"))["change"] if e["kind"] == "file"]
        self.assertEqual(len(files), 50)
        for name in files:
            data = (ROOT / name).read_bytes()
            with self.subTest(file=name):
                self.assertEqual(data[:4], b"fLaC")
                self.assertEqual((int.from_bytes(data[18:26], "big") >> 36 & 31) + 1, 16)

    def group(self, classic):
        """The FileNames that a classic row's HD redirect plays."""
        rows = list(self.sounds.values())
        head = self.sounds[self.sounds[classic]["Redirect"]]
        start = int(head["*Index"])
        return [r["FileName"].rsplit("\\", 1)[1] for r in rows[start:start + max(1, int(head["Group Size"]))]]

    def test_each_classic_sound_plays_the_listed_files_in_hd(self):
        def some(stem, *ids):
            return [f"{stem}{i}.flac" for i in ids]
        expected = {
            "cursor_identify_ready": ["identifyready.flac"],
            "cursor_level_up_hireling": ["leveluphireling.flac"],
            "amazon_valkyrie_appear": ["valkyrieappear1.flac"],
            "amazon_valkyrie_cast": ["valkyriecast.flac"],
            "amazon_valkyrie_attack_1": some("valkyrieattack", 1, 2, 3, 4),
            "amazon_valkyrie_hit_1": some("valkyriehit", 1, 2, 3, 4),
            "amazon_valkyrie_death": ["valkyriedeath1.flac"],
            "druid_meteor_explode_1": some("explosionlarge", 5) + some("largefireimpact", 1, 2, 3) + some("explosionlarge", 2, 4),
            "druid_shockwave": ["shockwave.flac"],
            "paladin_handofgod_bolt": ["handofgodbolt.flac"],
            "sorceress_thunder_cast": ["thundercast.flac"],
            "explosion_large_1": some("explosionlarge", 2, 4, 5),
            "impact_arrow_1": some("arrow", 1, 2, 3, 4, 5, 6, 8),
            "impact_punch_1": some("blow", 1, 2, 3, 4) + some("blow_heavy", 1, 2, 3, 4),
            "impact_double_1": ["critical_shot.flac"] + some("double", 1, 2, 3),
            "impact_fire_1": [f"impact_fire_{i}_hd.flac" for i in (1, 2, 3)],
            "impact_fire_layer_1": [f"impact_fire_layer_{i}_hd.flac" for i in (1, 2, 3)],
            "impact_goo_1": some("goohit", 1, 2, 3, 4, 5),
            "impact_stone_1": some("stone", 1, 2, 3),
        }
        for classic, files in expected.items():
            with self.subTest(sound=classic):
                self.assertEqual(self.group(classic), files)

    def test_the_lobby_gem_keeps_d2rs_own_sound(self):
        self.assertFalse((ROOT / "files/data/hd/global/sfx/cursor" / "cursor_lobby_gem_hd.flac").exists())

    def test_only_the_colossal_madawcs_storm_plays_eye_of_zeus_on_its_own_row(self):
        using = [(name, column) for name, row in self.skills.items() for column, value in row.items() if value == NEW]
        self.assertEqual(using, [("Colossal Thunder Storm", "stsound")])
        monsters = table("monstats.txt", "Id")
        casters = [name for name, row in monsters.items() if "Colossal Thunder Storm" in row.values()]
        self.assertEqual(casters, ["colossal2"])
        self.assertEqual(self.skills["UberMadawcLightningStorm"]["stsound"], "sorceress_cast_lightning")
        row = self.sounds[NEW]
        self.assertEqual((row["FileName"], row["Defer Inst"], row["Redirect"]), ("skill\\amazon\\eyeofzeus.flac", "1", ""))

    def test_inner_sight_keeps_its_vanilla_sound(self):
        self.assertEqual(self.skills["Inner Sight"]["stsound"], "amazon_eyeofzeus")
        self.assertEqual(self.sounds["amazon_eyeofzeus"]["Redirect"], "amazon_eyeofzeus_hd")
        self.assertEqual(self.sounds["amazon_eyeofzeus_hd"]["FileName"], "skill\\amazon\\eyeofzeus_hd.flac")


if __name__ == "__main__":
    unittest.main()
