"""tools/map_clear_sizes.py on a made-up layout: no game install needed (BRODIABLO/Diablo#1798)."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import map_clear_sizes as sizes   # noqa: E402


def ds1(width: int, height: int, drawn, wall=lambda x, y: False, style=lambda x, y: 0) -> bytes:
    """A version 18 DS1 with one wall layer (a straight wall on every cell `wall` accepts) and a floor tile of
    `style` on every cell `drawn` accepts."""
    cells = width * height
    at = [(i % width, i // width) for i in range(cells)]
    head = struct.pack("<8i", 18, width - 1, height - 1, 0, 0, 0, 1, 1)
    walls = struct.pack(f"<{cells}I", *[1 if wall(x, y) else 0 for x, y in at])
    orientations = struct.pack(f"<{cells}I", *[1 if wall(x, y) else 0 for x, y in at])
    floor = [1 | style(x, y) << 20 if drawn(x, y) else 0 for x, y in at]
    return head + walls + orientations + struct.pack(f"<{cells}I", *floor)


BLOCKS = {(0, 0, 0): 0, (0, 30, 0): 0}   # the floors' DT1 keys, every sub-tile walkable


def mon(**columns) -> dict:
    return {"MinGrp": "0", "MaxGrp": "0", "PartyMin": "0", "PartyMax": "0", "minion1": "", "minion2": "",
            "sparsePopulate": "", "BaseId": "", "Rarity": "1", "isSpawn": "1", "npc": "", "killable": "1", **columns}


class MapClearSizes(unittest.TestCase):
    def setUp(self):
        width, height, floor, free = sizes.layout(ds1(24, 8, lambda x, y: x < 16), BLOCKS)
        self.width, self.height, self.free = width, height, free
        self.rooms = sizes.room_walk(width, floor, free)

    def test_walkable_rooms(self):
        self.assertEqual({(0, 0), (1, 0)}, set(self.rooms))
        self.assertEqual([(64, 1600), (64, 1600)], [(c, len(t)) for c, t in self.rooms.values()])

    def test_packs_of_whole_rooms(self):
        whole = sizes.expected_packs(self.width, self.height, self.rooms, 1980)
        self.assertAlmostEqual(2 * 13 * 13 * 1981 / 100000, whole)

    def test_a_room_without_walls_is_one_box(self):
        boxes = sizes.roll_boxes(ds1(9, 9, lambda x, y: True))
        self.assertEqual({(0, 0): [(0, 0, 40, 40)]}, boxes)

    def test_walls_cut_a_room_into_boxes(self):
        boxes = sizes.roll_boxes(ds1(9, 9, lambda x, y: True, wall=lambda x, y: x == 4))[(0, 0)]
        # Each box loses the remainder of its own rolls: fewer than the whole room's 169.
        self.assertGreater(len(boxes), 1)
        self.assertLess(sum((right - left) // 3 * ((bottom - top) // 3) for left, top, right, bottom in boxes), 169)

    def test_a_blank_floor_region_is_not_rolled(self):
        data = ds1(9, 9, lambda x, y: True, style=lambda x, y: 30)
        self.assertEqual({(0, 0): []}, sizes.roll_boxes(data))

    def test_packs_of_boxes_need_a_free_point(self):
        width, height, floor, free = sizes.layout(ds1(8, 8, lambda x, y: x < 4), BLOCKS)
        rooms = sizes.room_walk(width, floor, free)
        boxes = {(0, 0): [(0, 0, 20, 40), (20, 0, 40, 40)]}
        packs = sizes.expected_packs(width, height, rooms, 1980, boxes, free)
        self.assertAlmostEqual(6 * 13 * 1981 / 100000, packs)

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

    def test_every_member_of_a_group_brings_its_own_party(self):
        party = {"MinGrp": "2", "MaxGrp": "4", "PartyMin": "1", "PartyMax": "3"}
        monstats = {"fetish": mon(**party, minion1="fetish"), "fallen": mon(**party, minion1="fallen", BaseId="fallen1"),
                    "scarab": mon(**party, minion1="scarab", BaseId="scarab1"), "no minion": mon(**party)}
        self.assertEqual(3 * (1 + 2), sizes.pack_size("fetish", monstats))
        # The populator makes one fallen or scarab, whatever its group columns say.
        self.assertEqual(1 + 2, sizes.pack_size("fallen", monstats))
        self.assertEqual(1 + 2, sizes.pack_size("scarab", monstats))
        self.assertEqual(3, sizes.pack_size("no minion", monstats))

    def test_monsters(self):
        monstats = {"a": mon(MinGrp="2", MaxGrp="4"), "b": mon(MinGrp="1", MaxGrp="1", minion1="a",
                                                               PartyMin="2", PartyMax="4", Rarity="3")}
        self.assertEqual(3, sizes.pack_size("a", monstats))
        self.assertEqual(4, sizes.pack_size("b", monstats))
        level = {"NumMon": "2", "nmon1": "a", "nmon2": "b", "MonUMin(H)": "0", "MonUMax(H)": "0"}
        self.assertAlmostEqual(100 * 3.75, sizes.random_monsters(level, 100, monstats))
        boss = {**level, "MonUMin(H)": "10", "MonUMax(H)": "10"}
        # MonUMin and MonUMax count boss monsters, and a champion pack holds three of them: 10 are 10 / 1.4 packs.
        self.assertAlmostEqual((100 - 10 / 1.4) * 3.75 + 10 / 1.4 * 5.0, sizes.random_monsters(boss, 100, monstats))
        supers = {"Boss": {"MinGrp": "2", "MaxGrp": "4"}}
        places = ["a", "Boss", "place_champion", "place_reanimateddead", "place_nothing"]
        self.assertEqual(1 + 4 + 3 + 1, sizes.placed_monsters([0, 1, 2, 3, 4], places, monstats, supers))


if __name__ == "__main__":
    unittest.main()
