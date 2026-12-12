"""pd2_25d_automap (#2325) checks on synthetic maps: custom walls, cel and layer ranges, alignment, connectivity,
collision boundaries and duplicate lines."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_25d_automap as A  # noqa: E402
from reference_data import json_digest, load  # noqa: E402

HEAD = "LevelName\tTileName\tStyle\tStartSequence\tEndSequence\t*Type1\tCel1\t*Type2\tCel2\t*Type3\tCel3\t*Type4\tCel4"


def tile_files(path):
    return {(r.get("Name", ""), v.strip().replace("\\", "/").lower()) for r in A.table(path)
            for k, v in r.items() if k.startswith("File ") and v.strip() not in ("", "0")}


def reference(stock):
    paths = {f for _name, f in tile_files(stock.path("data/global/excel/lvltypes.txt"))}
    # PD2 type 43 lists these extra paths, outside the stock table (#2370).
    for path in ("act1/outdoors/blank.dt1", "act2/palace/wall.dt1"):
        if not stock.exists("data/global/tiles/" + path):
            raise ValueError(f"stock CASC lacks the pinned tile {path}")
        paths.add(path)
    return sorted(json_digest(path) for path in paths)


def automap(*rows):
    return "\n".join([HEAD] + ["\t".join(map(str, (lt, code, st, a, b, "x", cel, "", -1, "", -1, "", -1)))
                               for lt, code, st, a, b, cel in rows]) + "\n"


def box(w, h, wall_x):
    """A w x h tile room: floor everywhere, a wall column at wall_x blocking its subtiles. -> (tiles, walk, blocked)."""
    tiles = [(x, y, "fl", 0, 0) for x in range(w) for y in range(h)]
    tiles += [(wall_x, y, "wl", 9, 1) for y in range(h)]
    blocked = {(wall_x * 5 + sx, y * 5 + sy) for y in range(h) for sx in range(5) for sy in range(5)}
    walk = {(x, y) for x in range(w * 5) for y in range(h * 5)} - blocked
    return tiles, walk, blocked


LEVELS = [{"Id": "170", "Act": "4", "Layer": "98", "OffsetX": "3000", "OffsetY": "1300", "SizeX": "47", "SizeY": "23"},
          {"Id": "131", "Act": "4", "Layer": "98", "OffsetX": "3000", "OffsetY": "1000", "SizeX": "40", "SizeY": "52"}]
PLAN = {"template": {"wl": 20, "wr": 21}, "bright": {}}


class RowTests(unittest.TestCase):
    def test_a_custom_wall_row_draws_on_its_tiles_only(self):
        rows = A.read_rows(automap(("4 Town", "fl", 12, 4, 4, 1084), ("4 Town", "wl", 9, 1, 1, 20)))["4 Town"]
        tiles, walk, blocked = box(4, 3, 2)
        rep = A.check(tiles, rows, [("4 Town", "wl", 9, 1, 20)], PLAN, walk, blocked, LEVELS, 170, {})
        self.assertEqual(rep["problems"], [])
        self.assertEqual(rep["drawn"], {"wl": 3})
        self.assertEqual(rep["collision"]["boundary_tiles_with_line"], 3)

    def test_any_sequence_row_is_the_fallback(self):
        rows = [("wl", 9, -1, -1, [30]), ("wl", 9, 2, 4, [31])]
        self.assertEqual(A.lookup(rows, "wl", 9, 3), [31])
        self.assertEqual(A.lookup(rows, "wl", 9, 7), [30])
        self.assertIsNone(A.lookup(rows, "wr", 9, 3))

    def test_cel_past_the_atlas_fails(self):
        self.assertEqual(A.bad_cels([("wl", 9, 1, 1, [1499]), ("wr", 9, 1, 1, [1498])]), ["wl 9 1-1 cel 1499"])

    def test_overlapping_rows_are_duplicates(self):
        rows = [("wl", 9, 1, 4, [20]), ("wl", 9, 4, 6, [21]), ("wl", 9, 7, 7, [22]), ("wl", 9, -1, -1, [1]),
                ("wl", 9, -1, -1, [2]), ("wr", 9, 1, 4, [20])]
        self.assertEqual(A.duplicate_rows(rows), ["wl 9: 1-4 and 4-6", "wl 9: -1--1 and -1--1"])

    def test_two_layers_stacking_one_line_fail(self):
        cells = A.drawn([(1, 1, "wl", 9, 1), (1, 1, "wl", 9, 1), (2, 1, "wl", 9, 1)], [("wl", 9, 1, 1, [20])])
        self.assertEqual(A.duplicate_lines(cells), ["cel 20 twice at (1, 1)"])

    def test_a_row_with_another_codes_cel_is_misaligned(self):
        added = [("4 Town", "wl", 9, 1, 20), ("4 Town", "wr", 9, 1, 20)]
        self.assertEqual(A.misaligned(added, PLAN), ["wr 9 1 cel 20"])


class LayerTests(unittest.TestCase):
    def test_shared_layer_apart_is_fine(self):
        self.assertEqual(A.layer_problems(LEVELS, 170), [])

    def test_overlap_on_a_shared_layer_fails(self):
        lv = [dict(LEVELS[0]), dict(LEVELS[1], OffsetY="1290")]
        self.assertEqual(A.layer_problems(lv, 170), ["level 170 overlaps level 131 on Layer 98"])

    def test_layer_past_the_map_memory_fails(self):
        self.assertEqual(A.layer_problems([dict(LEVELS[0], Layer="100")], 170), ["level 170 Layer 100 is not 1..99"])


class CollisionTests(unittest.TestCase):
    def test_a_wall_splits_the_room_and_lines_its_boundary(self):
        tiles, walk, blocked = box(5, 2, 2)
        col = A.collision(walk, blocked, [(2, 0, "wl", 20)])
        self.assertEqual(col["components"], [100, 100])
        self.assertEqual((col["boundary_tiles"], col["boundary_tiles_with_line"]), (2, 1))
        self.assertEqual(col["lines_on_open_tiles"], [])

    def test_a_line_where_you_can_walk_fails(self):
        tiles, walk, blocked = box(4, 2, 3)
        rows = [("wl", 9, 1, 1, [20]), ("wr", 0, 0, 0, [21])]
        rep = A.check(tiles + [(0, 0, "wr", 0, 0)], rows, [], PLAN, walk, blocked, LEVELS, 170, {})
        self.assertEqual(rep["problems"], ["line on an open tile (0, 0)"])

    def test_bad_marker_cel_fails(self):
        tiles, walk, blocked = box(2, 1, 1)
        rep = A.check(tiles, [], [], PLAN, walk, blocked, LEVELS, 170, {"installed_cels": [1600]})
        self.assertEqual(rep["problems"], ["bad marker cel 1600"])


class OwnKeyTests(unittest.TestCase):
    """Level 170 shares type 26 ('4 Town') with the Pandemonium Fortress (103): rows go only on keys 103 never draws."""
    TOWN = [("fl", 12, 4, 4, [1084])]                       # 4 Town's own rows (stairs)
    MESA = [("fl", 11, 0, 0, [460]), ("fl", 11, 1, 1, [461])]   # the borrow type's rows for the same floor tiles
    LEVEL = [(0, 0, "fl", 11, 0), (1, 0, "fl", 11, 1), (2, 0, "fl", 16, 1), (3, 0, "wl", 3, 1)]
    FORTRESS = {("fl", 11, 0), ("fl", 16, 1), ("wl", 3, 1), ("fl", 12, 4)}   # keys 103 draws

    def built(self):
        keys = A.free_keys(self.LEVEL, self.FORTRESS, self.MESA)
        return keys, self.TOWN + [(c, st, sq, sq, cels) for _lt, c, st, sq, cels in
                                  A.borrowed_rows(keys, self.MESA, "4 Town")]

    def test_170s_own_floor_gets_a_row_and_103_is_unchanged(self):
        keys, built = self.built()
        self.assertEqual(keys, {("fl", 11, 1)})            # fl 11 0 and the wall are 103's keys too: no row
        self.assertEqual(A.drawn(self.LEVEL, built), [(1, 0, "fl", 461)])
        self.assertEqual(A.stock_changes(self.TOWN, built, self.FORTRESS), [])
        fort = [(0, 0, c, st, sq) for c, st, sq in sorted(self.FORTRESS)]
        self.assertEqual(A.drawn(fort, built), A.drawn(fort, self.TOWN))

    def test_a_row_on_a_shared_key_is_caught(self):
        self.assertEqual(A.stock_changes(self.TOWN, self.TOWN + [("wl", 3, 1, 1, [21])], self.FORTRESS), ["wl 3 1"])

    def test_appended_rows_keep_crlf_and_read_back(self):
        text = A.append_rows(automap(("4 Town", "fl", 12, 4, 4, 1084)).replace("\n", "\r\n"),
                             [("4 Town", "fl", 11, 1, [461])])
        self.assertTrue(text.endswith("-1\r\n") and "\n" not in text.replace("\r\n", ""))
        self.assertEqual(A.read_rows(text)["4 Town"][-1], ("fl", 11, 1, 1, [461]))

    def test_added_rows_join_their_own_level_type_block(self):
        # D2R keeps only a type's last contiguous run (#2561, #2563): rows go at the end of their type's block
        base = automap(("1 Wilderness", "fl", 0, 0, 0, 1), ("4 Town", "fl", 12, 4, 4, 1084), ("5 Mesa", "fl", 1, 0, 0, 7))
        text = A.append_rows(base, [("5 Mesa", "wl", 2, 2, [8]), ("9 New", "fl", 0, 0, [3]), ("4 Town", "fl", 11, 1, [461]),
                                    ("1 Wilderness", "fl", 0, 1, [2]), ("9 New", "fl", 0, 1, [4]), ("4 Town", "fl", 11, 5, [465])])
        names = [r.split("\t")[0] for r in text.splitlines()[1:]]
        self.assertEqual(names, ["1 Wilderness"] * 2 + ["4 Town"] * 3 + ["5 Mesa"] * 2 + ["9 New"] * 2)
        self.assertEqual(A.read_rows(text)["4 Town"], [("fl", 12, 4, 4, [1084]), ("fl", 11, 1, 1, [461]), ("fl", 11, 5, 5, [465])])
        self.assertEqual([r for r in text.splitlines() if "pd2r25d" not in r], base.splitlines())  # stock rows, same order

    def test_mixed_line_ends_and_short_rows_keep_blocks(self):
        head, a, b, c, _ = automap(("A", "fl", 0, 0, 0, 1), ("B", "fl", 0, 0, 0, 2), ("C", "fl", 0, 0, 0, 3)).split("\n")
        base = head + "\r\n" + a + "\n" + b + "\r\n\r\n" + c + "\r\n"  # a stray LF and a blank row
        names = [r.split("\t")[0] for r in A.append_rows(base, [("B", "fl", 0, 1, [4])]).splitlines()[1:]]
        self.assertEqual(names, ["A", "B", "B", "", "C"])

    def test_a_short_row_before_a_later_level_name_column(self):
        # LevelName in column 1: a comment row and a blank row inside B's block neither raise nor split it
        base = "*c\tLevelName\tTileName\tStyle\tStartSequence\tEndSequence\tCel1\nx\tB\tfl\t0\t0\t0\t1\n*note\n\nx\tB\tfl\t1\t0\t0\t2\n"
        text = A.append_rows(base, [("B", "fl", 2, 0, [3])])
        self.assertEqual(text.splitlines()[-1], "\tB\tfl\t2\t0\t0\t3")

    def test_a_split_base_is_refused(self):
        base = automap(("4 Town", "fl", 0, 0, 0, 1), ("4 Mesa", "fl", 0, 0, 0, 2), ("4 Town", "fl", 0, 1, 1, 3))
        with self.assertRaises(A.AutomapError):
            A.append_rows(base, [("4 Town", "fl", 11, 1, [461])])


ROOT = Path(__file__).resolve().parents[2]
# the build's own keys of level 170 (pd2_25d_automap build: no stock 4 Town map draws them; 4 Mesa's rows)
OWN_ROWS = {("fl", 11, 1, 1, (461,)), ("fl", 11, 5, 5, (465,)), ("fl", 11, 7, 7, (467,)), ("fl", 11, 9, 9, (468,)),
            ("fl", 15, 19, 19, (1100,)), ("fl", 15, 20, 20, (1101,))}


class CommittedTableTests(unittest.TestCase):
    """files/data: D2R's 19 '4 Town' rows untouched plus level 170's own-key rows; lvltypes lists only shipped DT1s."""

    def test_4_town_rows(self):
        rows = A.read_rows((ROOT / "files/data/global/excel/automap.txt").read_text("utf-8"))["4 Town"]
        self.assertEqual(rows[:19], [r for r in rows if r[1] == 12])
        self.assertEqual({(c, st, a, b, tuple(cel)) for c, st, a, b, cel in rows[19:]}, OWN_ROWS)
        self.assertEqual(A.duplicate_rows(rows) + A.bad_cels(rows), [])

    def test_every_lvltypes_dt1_ships_or_is_d2rs(self):
        stock = set(load("checks")["pd2_25d_automap"])
        tiles = ROOT / "files/data/global/tiles"
        shipped = {q.relative_to(tiles).as_posix().lower() for q in tiles.rglob("*.dt1")} if tiles.is_dir() else set()

        missing = sorted(f"{n}: {f}" for n, f in tile_files(ROOT / "files/data/global/excel/lvltypes.txt")
                         if json_digest(f) not in stock and f not in shipped)
        self.assertEqual(missing, [], "a lvltypes DT1 that neither ships nor is D2R's crashes the game at start")


if __name__ == "__main__":
    unittest.main()
