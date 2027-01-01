"""BRODIABLO/Diablo#2183: Mephisto's three council members stand at Project Diablo 2's places.

Level 102 is one preset. The test reads the files the level's lvlprest row names, so a row that
goes back to D2R's path fails too.
"""
import csv
import hashlib
import struct
import unittest
from pathlib import Path

DATA = Path(__file__).resolve().parents[2] / "files" / "data"
MEPHISTO_COMPLEX = "102"
MEPHISTO, BREMM, WYAND, MAFFER = 22, 35, 37, 38  # the preset's unit ids, type 1
PD2_PLACES = {MEPHISTO: (40, 65), BREMM: (47, 66), WYAND: (78, 48), MAFFER: (79, 88)}
# D2R 3.4's own files: everything but the three council places stays theirs.
D2R_PLACES = {BREMM: (120, 70), WYAND: (103, 18), MAFFER: (103, 123)}
D2R_PLACE_OFFSETS = {BREMM: 35600, MAFFER: 35620, WYAND: 35640}
MEPHISTO_PLACE_OFFSET = 35800
D2R_DS1_SHA256 = "1db568bc8183efc862468647ef5245109fe396e2178d3749591e594a25750f93"
D2R_PRESET_SHA256 = "947c75cea2a26d55c17f45d44f3c2fad25acd74820f5156b6e7a3c2a35824802"


def named_ds1() -> str:
    with (DATA / "global" / "excel" / "lvlprest.txt").open(encoding="latin-1", newline="") as f:
        (row,) = [r for r in csv.DictReader(f, delimiter="\t") if r["LevelId"] == MEPHISTO_COMPLEX]
    return row["File1"].lower()


class CouncilPlaces(unittest.TestCase):
    def ds1(self) -> bytes:
        path = DATA / "global" / "tiles" / named_ds1()
        self.assertTrue(path.is_file(), f"lvlprest names {named_ds1()}, which the mod does not hold")
        return path.read_bytes()

    def test_places(self):
        data = self.ds1()
        places = {}
        for unit, offset in D2R_PLACE_OFFSETS.items():
            kind, found, x, y = struct.unpack_from("<4i", data, offset)
            self.assertEqual((kind, found), (1, unit))
            places[unit] = (x, y)
        places[MEPHISTO] = struct.unpack_from("<2i", data, MEPHISTO_PLACE_OFFSET + 8)
        self.assertEqual(struct.unpack_from("<2i", data, MEPHISTO_PLACE_OFFSET), (1, MEPHISTO))
        self.assertEqual(places, PD2_PLACES)

    def test_rest_of_level_is_d2rs(self):
        data = bytearray(self.ds1())
        for unit, offset in D2R_PLACE_OFFSETS.items():
            struct.pack_into("<2i", data, offset + 8, *D2R_PLACES[unit])
        self.assertEqual(hashlib.sha256(data).hexdigest(), D2R_DS1_SHA256)

    def test_scenery_is_d2rs(self):
        # D2R takes a DS1's walls and buildings from the HD preset at the same path.
        preset = DATA / "hd" / "env" / "preset" / named_ds1().replace(".ds1", ".json")
        self.assertTrue(preset.is_file(), f"no HD preset for {named_ds1()}")
        self.assertEqual(hashlib.sha256(preset.read_bytes()).hexdigest(), D2R_PRESET_SHA256)


if __name__ == "__main__":
    unittest.main()
