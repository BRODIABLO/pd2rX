"""tools/map_clear_sizes.py on a made-up layout: no game install needed (BRODIABLO/Diablo#1798)."""
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import map_clear_sizes as sizes   # noqa: E402


def ds1(width: int, height: int, drawn, wall=lambda x, y: False, style=lambda x, y: 0, act: int = 0) -> bytes:
    """A version 18 DS1 with one wall layer (a straight wall on every cell `wall` accepts) and a floor tile of
    `style` on every cell `drawn` accepts."""
    cells = width * height
    at = [(i % width, i // width) for i in range(cells)]
    head = struct.pack("<8i", 18, width - 1, height - 1, act, 0, 0, 1, 1)
    walls = struct.pack(f"<{cells}I", *[1 if wall(x, y) else 0 for x, y in at])
    orientations = struct.pack(f"<{cells}I", *[1 if wall(x, y) else 0 for x, y in at])
    floor = [1 | style(x, y) << 20 if drawn(x, y) else 0 for x, y in at]
    return head + walls + orientations + struct.pack(f"<{cells}I", *floor)


BLOCKS = {(0, 0, 0): 0, (0, 30, 0): 0}   # the floors' DT1 keys, every sub-tile walkable


def placed(width: int, height: int, objects: list, act: int = 0) -> bytes:
    """A DS1 of blank cells with these objects [(type, id, x, y in sub-tiles)]."""
    records = b"".join(struct.pack("<5i", *o, 0) for o in objects)
    return ds1(width, height, lambda x, y: False, act=act) + bytes(4 * width * height) + struct.pack("<i", len(objects)) + records


SIZES = {"1": {"SizeX": "1"}, "3": {"SizeX": "3"}}   # monstats2.txt


def total(*args, **kwargs) -> float:
    """The packs of every footprint size."""
    return sum(sizes.expected_packs(*args, **kwargs).values())


def mon(**columns) -> dict:
    return {"MonStatsEx": "1", "MinGrp": "0", "MaxGrp": "0", "PartyMin": "0", "PartyMax": "0", "minion1": "", "minion2": "",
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
        whole = total(self.width, self.height, self.rooms, 1980, self.free)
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
        packs = total(width, height, rooms, 1980, free, boxes)
        self.assertAlmostEqual(6 * 13 * 1981 / 100000, packs)

    def test_a_pack_needs_room_for_its_footprint(self):
        # A passage one sub-tile wide holds a monster of SizeX 1, and no cross or square.
        free = bytearray(40 * 40)
        free[10 * 40:11 * 40] = bytes([1]) * 40
        rooms = {(0, 0): (64, list(range(400, 440)))}

        def packs(footprints):
            return total(8, 8, rooms, 1980, free, footprints=footprints)
        small = packs({1: 1})
        self.assertGreater(small, 0)
        self.assertEqual((0, 0), (packs({2: 1}), packs({3: 1})))
        self.assertAlmostEqual(small / 4, packs({1: 1, 3: 3}))
        # Three sub-tiles wide: the square finds its centre line.
        free[9 * 40:12 * 40] = bytes([1]) * 120
        self.assertGreater(packs({3: 1}), 0)

    def test_no_pack_near_the_arrival_point(self):
        def packs(refused, warp_dist, boxes=None):
            return total(8, 8, {(0, 0): self.rooms[(0, 0)]}, 1980, self.free, boxes, refused=refused,
                         warp_dist=warp_dist)
        whole = packs([], 0)
        self.assertGreater(whole, 0)
        self.assertEqual(0, packs([(20, 20)], 3000))
        self.assertEqual(whole, packs([(2000, 2000)], 3000))
        # The squared distance is compared: a point WarpDist away is allowed, a nearer one is not.
        one = {(0, 0): [(0, 0, 3, 3)]}   # its inner points: (1, 1), (1, 2), (2, 1), (2, 2)
        self.assertEqual(packs([], 0, one), packs([(11, 1)], 81, one))
        self.assertEqual(0, packs([(1, 1)], 3, one))

    def test_a_refused_footprint_leaves_the_smaller_monsters(self):
        # A pack of 4 small monsters or of 1 large one, equally rare: where the large one rarely finds room, the packs
        # that do appear are mostly the small ones.
        monstats = {"small": mon(MinGrp="4", MaxGrp="4"), "large": mon(MinGrp="1", MaxGrp="1", MonStatsEx="3")}
        level = {"NumMon": "2", "nmon1": "small", "nmon2": "large", "MonUMin(H)": "0", "MonUMax(H)": "0"}

        def monsters(packs):
            return sum(sizes.random_monsters(level, packs, monstats, SIZES))
        self.assertAlmostEqual(10 * 4, monsters({1: 10, 3: 0}))
        self.assertAlmostEqual(8 * 4 + 2 * 1, monsters({1: 8, 3: 2}))

    def test_footprints_of_a_level(self):
        monstats = {"a": mon(MonStatsEx="a", Rarity="1"), "b": mon(MonStatsEx="big", Rarity="3"),
                    "c": mon(MonStatsEx="big", isSpawn="")}
        monstats2 = {"a": {"SizeX": "1"}, "big": {"SizeX": "3"}}
        level = {"nmon1": "a", "nmon2": "b", "nmon3": "c"}
        self.assertEqual({1: 1, 3: 3}, sizes.footprints(level, monstats, monstats2))
        self.assertEqual({1: 1}, sizes.footprints({"nmon1": ""}, monstats, monstats2))

    def test_the_arrival_point_of_a_waypoint(self):
        objects = [{"Class": "Chest", "SubClass": "1"}, {"Class": "Waypoint", "SubClass": "64"}]
        preset = [{"Index": "7", "Act": "1", "ObjectClass": "Waypoint"},
                  {"Index": "3", "Act": "1", "ObjectClass": "Chest"}]
        ids = sizes.waypoint_ids(preset, objects)
        self.assertEqual({(1, 7)}, ids)
        data = placed(24, 16, [(2, 7, 93, 47), (2, 3, 1, 1), (1, 7, 2, 2)])
        # The waypoint's cell (a multiple of 5 sub-tiles) and the centre of its room of 40 sub-tiles.
        self.assertEqual([(90, 45), (100, 60)], sizes.arrival_points(data, ids))
        self.assertEqual([], sizes.arrival_points(placed(24, 16, []), ids))

    def test_path_joins_the_two_rooms(self):
        tiles, areas = sizes.path_length(self.width, self.free, self.rooms)
        self.assertEqual(1, areas)
        self.assertAlmostEqual(8, tiles, delta=0.5)

    def test_separate_areas_that_share_rooms(self):
        # Two strips no walk joins, in the same three rooms: every room's point lies in the larger strip.
        width, _height, floor, free = sizes.layout(ds1(24, 8, lambda x, y: y != 3), BLOCKS)
        self.assertEqual(2, sizes.path_length(width, free, sizes.room_walk(width, floor, free))[1])

    def test_separate_areas_are_printed_as_a_range(self):
        row, elites = ("m01", "A", 1, 3, [1, 2, 3], [4, 5, 6]), [7.4, 8, 9.6]
        self.assertIn("| 4-6 | 1-3 | yes | 7 | 8 | 10 |", sizes.render([(*row, [1, 5 / 3, 3], "yes", elites)]))
        self.assertIn("| 4-6 | 2 | no | 7 | 8 | 10 |", sizes.render([(*row, [2, 2, 2], "no", elites)]))

    def test_every_member_of_a_group_brings_its_own_party(self):
        party = {"MinGrp": "2", "MaxGrp": "4", "PartyMin": "1", "PartyMax": "3"}
        monstats = {"fetish": mon(**party, minion1="fetish"), "fallen": mon(**party, minion1="fallen", BaseId="fallen1"),
                    "scarab": mon(**party, minion1="scarab", BaseId="scarab1"), "no minion": mon(**party)}
        self.assertEqual(3 * (1 + 2), sizes.pack_size("fetish", monstats))
        # The populator makes one fallen or scarab, whatever its group columns say.
        self.assertEqual(1 + 2, sizes.pack_size("fallen", monstats))
        self.assertEqual(1 + 2, sizes.pack_size("scarab", monstats))
        self.assertEqual(3, sizes.pack_size("no minion", monstats))

    def test_preset_monsters_go_by_the_act_of_the_ds1_header(self):
        # The level is in act V, the DS1 says act II: id 0 is act II's first monpreset row.
        monstats = {"spire": mon(), "elite": mon(), "boss": mon()}
        places = {2: ["spire", "boss"], 5: ["Elite", "elite"]}
        supers = {"Elite": {"MinGrp": "6", "MaxGrp": "6", "Stacks": "0"}}
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "a.ds1"
            path.write_bytes(placed(24, 16, [(1, 0, 1, 1), (1, 0, 2, 2), (1, 1, 3, 3), (2, 0, 4, 4)], act=1))
            self.assertEqual((3, 0, 0, 0), sizes.preset_monsters(path, places, monstats, supers))

    def test_monsters(self):
        monstats = {"a": mon(MinGrp="2", MaxGrp="4"), "b": mon(MinGrp="1", MaxGrp="1", minion1="a",
                                                               PartyMin="2", PartyMax="4", Rarity="3")}
        self.assertEqual(3, sizes.pack_size("a", monstats))
        self.assertEqual(4, sizes.pack_size("b", monstats))
        level = {"NumMon": "2", "nmon1": "a", "nmon2": "b", "MonUMin(H)": "0", "MonUMax(H)": "0"}
        self.assertEqual((375, 0, 0, 0), sizes.random_monsters(level, {1: 100}, monstats, SIZES))
        boss = {**level, "MonUMin(H)": "10", "MonUMax(H)": "10"}
        # MonUMin and MonUMax count boss monsters, and a champion pack holds three of them: 10 are 10 / 1.4 packs.
        # A fifth of the packs are champions; every unique has 4.5 minions.
        packs = 10 / 1.4
        for expected, got in zip(((100 - packs) * 3.75, packs * 0.2 * 3, packs * 0.8, packs * 0.8 * 4.5),
                                 sizes.random_monsters(boss, {1: 100}, monstats, SIZES), strict=True):
            self.assertAlmostEqual(expected, got)
        # Hell adds 2 to a superunique's minions, unless it has none.
        supers = {"Boss": {"MinGrp": "2", "MaxGrp": "4", "Stacks": "0"}, "Again": {"MinGrp": "0", "MaxGrp": "0", "Stacks": "1"}}
        places = ["a", "Boss", "place_champion", "place_reanimateddead", "place_nothing"]
        # normal, champions, uniques, minions: a superunique counts as a unique
        self.assertEqual((2, 3, 1, 5), sizes.placed_monsters([0, 1, 2, 3, 4], places, monstats, supers))
        self.assertEqual((0, 0, 1, 4.5), sizes.placed_monsters([0], ["place_unique_pack"], monstats, supers))
        # The game makes a superunique without Stacks once, however often the DS1 holds it.
        self.assertEqual((0, 0, 1, 5), sizes.placed_monsters([0, 0, 0], ["Boss"], monstats, supers))
        self.assertEqual((0, 0, 3, 0), sizes.placed_monsters([0, 0, 0], ["Again"], monstats, supers))


if __name__ == "__main__":
    unittest.main()
