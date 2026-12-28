"""tools/map_clear_sizes.py on a made-up layout: no game install needed (BRODIABLO/Diablo#1798)."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import map_clear_sizes as sizes   # noqa: E402


def ds1(width: int, height: int, drawn) -> bytes:
    """A version 18 DS1 with one empty wall layer and a floor tile on every cell `drawn` accepts."""
    cells = width * height
    head = struct.pack("<8i", 18, width - 1, height - 1, 0, 0, 0, 1, 1)
    floor = [1 if drawn(i % width, i // width) else 0 for i in range(cells)]
    return head + bytes(8 * cells) + struct.pack(f"<{cells}I", *floor)


BLOCKS = {(0, 0, 0): 0}   # the floor's DT1 key, every sub-tile walkable


def mon(**columns) -> dict:
    return {"MinGrp": "0", "MaxGrp": "0", "PartyMin": "0", "PartyMax": "0", "minion1": "", "minion2": "",
            "sparsePopulate": "", "Rarity": "1", "isSpawn": "1", "npc": "", "killable": "1", **columns}


class MapClearSizes(unittest.TestCase):
    def setUp(self):
        width, height, floor, free = sizes.layout(ds1(24, 8, lambda x, y: x < 16), BLOCKS)
        self.width, self.height, self.free = width, height, free
        self.rooms = sizes.room_walk(width, floor, free)

    def test_walkable_rooms(self):
        self.assertEqual({(0, 0), (1, 0)}, set(self.rooms))
        self.assertEqual([(64, 1600), (64, 1600)], [(c, len(t)) for c, t in self.rooms.values()])

    def test_packs_of_whole_rooms_and_of_floor_tiles(self):
        whole = sizes.expected_packs(self.width, self.height, self.rooms, False, 1980)
        tiles = sizes.expected_packs(self.width, self.height, self.rooms, True, 1980)
        self.assertAlmostEqual(2 * 173 * 1981 / 100000, whole)
        self.assertAlmostEqual(2 * 1600 / 9 * 1981 / 100000, tiles)

    def test_path_joins_the_two_rooms(self):
        tiles, areas = sizes.path_length(self.width, self.free, self.rooms)
        self.assertEqual(1, areas)
        self.assertAlmostEqual(8, tiles, delta=0.5)

    def test_separate_areas_that_share_rooms(self):
        # Two strips no walk joins, in the same three rooms: every room's point lies in the larger strip.
        width, _height, floor, free = sizes.layout(ds1(24, 8, lambda x, y: y != 3), BLOCKS)
        self.assertEqual(2, sizes.path_length(width, free, sizes.room_walk(width, floor, free))[1])

    def test_separate_areas_are_printed_as_a_range(self):
        row = ("m01", "A", 1, 3, [1, 2, 3], [4, 5, 6])
        self.assertIn("| 4-6 | 1-3 |", sizes.render([(*row, [1, 5 / 3, 3])]))
        self.assertIn("| 4-6 | 2 |", sizes.render([(*row, [2, 2, 2])]))

    def test_monsters(self):
        monstats = {"a": mon(MinGrp="2", MaxGrp="4"), "b": mon(MinGrp="1", MaxGrp="1", minion1="a",
                                                               PartyMin="2", PartyMax="4", Rarity="3")}
        self.assertEqual(3, sizes.pack_size("a", monstats))
        self.assertEqual(4, sizes.pack_size("b", monstats))
        level = {"NumMon": "2", "nmon1": "a", "nmon2": "b", "MonUMin(H)": "0", "MonUMax(H)": "0"}
        self.assertAlmostEqual(100 * 3.75, sizes.random_monsters(level, 100, monstats))
        boss = {**level, "MonUMin(H)": "10", "MonUMax(H)": "10"}
        self.assertAlmostEqual(90 * 3.75 + 10 * 5.0, sizes.random_monsters(boss, 100, monstats))
        supers = {"Boss": {"MinGrp": "2", "MaxGrp": "4"}}
        places = ["a", "Boss", "place_champion", "place_reanimateddead", "place_nothing"]
        self.assertEqual(1 + 4 + 3 + 1, sizes.placed_monsters([0, 1, 2, 3, 4], places, monstats, supers))


if __name__ == "__main__":
    unittest.main()
