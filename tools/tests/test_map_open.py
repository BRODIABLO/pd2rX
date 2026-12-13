"""Native map preset coordinates match the shipped DS1s."""
import csv
import re
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = (ROOT / "plugin/core-events/map_open.cpp").read_text("utf-8")
DS1 = ROOT / "files/data/global/tiles/pd2r25d/lucionvault.ds1"
# 1.13c's preset table slot (150 x act + id) of each object: act I 111 ConsolationChest (397), 140 preset_placeholder_A
SLOT = {"LucionChest": 111, "SacrificeAltar": 140}


def ds1_objects(path):
    """A version 18 DS1's act and (type, id, x, y) objects."""
    data = path.read_bytes()
    ver, w, h, act, tag, files = struct.unpack_from("<6i", data)
    assert ver == 18, ver
    pos = 24
    for _ in range(files):
        pos = data.index(b"\0", pos) + 1
    walls, floors = struct.unpack_from("<2i", data, pos)
    pos += 8 + (walls * 2 + floors + 1 + (tag in (1, 2))) * (w + 1) * (h + 1) * 4
    count = struct.unpack_from("<i", data, pos)[0]
    return act, [struct.unpack_from("<4i", data, pos + 4 + i * 20) for i in range(count)]


class TempleSpots(unittest.TestCase):
    def test_spots_are_the_ds1s_objects(self):
        spots = [(o, int(x), int(y)) for o, x, y in re.findall(r"\{(LucionChest|SacrificeAltar), (\d+), (\d+)\}", SOURCE)]
        act, objects = ds1_objects(DS1)
        wanted = {(SLOT[o], x, y) for o, x, y in spots}
        found = {(150 * act + i, x, y) for t, i, x, y in objects if t == 2 and i < 0 and 150 * act + i in SLOT.values()}
        self.assertEqual(len(spots), 11)
        self.assertEqual(wanted, found)  # every spot is the DS1's, and no chest or altar of the DS1 is left out


class DungeonPresets(unittest.TestCase):
    def test_every_variant_has_its_barrier_marker_and_boss(self):
        source = (ROOT / "plugin/core-events/maps/native_dungeon.cpp").read_text("utf-8")
        variants = {
            "realmoftorment1": (189, 0, 214, 304, "BlockerY", 42),
            "realmoftorment2": (189, 1, 304, 208, "BlockerX", 42),
            "realmoftorment3": (189, 2, 696, 289, "BlockerX", 42),
            "sanctuaryofsin": (194, 0, 398, 275, "BlockerY", 42),
            "sanctuaryofsinv2": (194, 1, 443, 250, "BlockerY", 42),
            "sanctuaryofsinv3": (194, 2, 413, 245, "BlockerY", 42),
            "dakenshar": (206, 0, 39, 234, "BlockerXWarp", 60),
        }
        anchors = {
            name: (int(level), int(variant), int(x), int(y), kind)
            for level, variant, x, y, kind, name in re.findall(
                r"\{(\d+), (\d+), (\d+), (\d+), (Blocker\w+)\},\s*// (\w+)", source
            )
        }
        self.assertEqual(anchors, {name: row[:5] for name, row in variants.items()})
        path = ROOT / "files/data/global/excel/lvlprest.txt"
        with path.open(encoding="utf-8") as table:
            presets = list(csv.DictReader(table, delimiter="\t"))
        for name, (level, variant, x, y, blocker, boss) in variants.items():
            with self.subTest(variant=name):
                act, objects = ds1_objects(DS1.with_name(f"{name}.ds1"))
                index = 136 if blocker == "BlockerY" else 135
                self.assertEqual(1, objects.count((2, index - 150 * act, x, y)))
                self.assertEqual(1, sum(t == 1 and row == boss for t, row, _, _ in objects))
                self.assertEqual(1, sum(row["LevelId"] == str(level) and
                                       row[f"File{variant + 1}"] == f"pd2r25d/{name}.ds1" for row in presets))

    def test_blocker_collision_and_mode_dispatch(self):
        path = ROOT / "files/data/global/excel/objects.txt"
        with path.open(encoding="utf-8") as table:
            rows = {row["Class"]: row for row in csv.DictReader(table, delimiter="\t")}
        for suffix, dims in (("x", ("1", "5")), ("y", ("5", "1"))):
            for warp in ("", "_warp"):
                name = f"bossblocker_{suffix}{warp}"
                with self.subTest(blocker=name):
                    row = rows[name]
                    self.assertEqual(dims, (row["SizeX"], row["SizeY"]))
                    self.assertEqual(("1", "1", "0"), tuple(row[f"HasCollision{i}"] for i in range(3)))
                    self.assertEqual("0", row["InitFn"])
                    self.assertEqual("" if warp else "0", row["OperateFn"])


if __name__ == "__main__":
    unittest.main()
