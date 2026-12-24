"""BRODIABLO/Diablo#1502: a map must not hold an exit tile its level has no warp for.

An exit tile is a wall cell of orientation 10 or 11 with a style below 8. The game looks up the level's
Warp<style> in lvlwarp.txt when it builds the room, and asserts (LvlTbls.cpp:817) when there is no such row.
"""
import csv
import struct
import unittest
from pathlib import Path

GLOBAL = Path(__file__).resolve().parents[2] / "files" / "data" / "global"
EXITS = (10, 11)


def rows(table: str) -> list[dict[str, str]]:
    with (GLOBAL / "excel" / f"{table}.txt").open(encoding="latin-1", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def exit_tiles(data: bytes) -> list[tuple[int, int, int]]:
    """(x, y, style) of every exit tile of a version 18 .ds1."""
    version, width, height, _, _, files = struct.unpack_from("<6I", data)
    if version != 18:
        raise ValueError(f"DS1 version {version}")
    width, height, at = width + 1, height + 1, 24
    for _ in range(files):
        at = data.index(b"\0", at) + 1
    walls, _ = struct.unpack_from("<2I", data, at)
    at += 8
    cells, found = width * height, []
    for _ in range(walls):
        tiles = struct.unpack_from(f"<{cells}I", data, at)
        orientations = struct.unpack_from(f"<{cells}I", data, at + 4 * cells)
        at += 8 * cells
        found += [(i % width, i // width, tiles[i] >> 20 & 63) for i, o in enumerate(orientations)
                  if o & 255 in EXITS and tiles[i] >> 20 & 63 < 8]
    return found


class ExitTiles(unittest.TestCase):
    def test_reader_finds_an_exit_tile(self) -> None:
        # 2 x 1 cells, one wall and one floor layer: an exit of style 3 at (1, 0), then a style 8 marker, not an exit
        for tile, want in ((0x80301181, [(1, 0, 3)]), (0x80800081, [])):
            data = struct.pack("<8I", 18, 1, 0, 2, 0, 0, 1, 1) + struct.pack("<4I", 0, tile, 0, 10)
            self.assertEqual(exit_tiles(data), want)

    def test_every_exit_tile_has_a_warp(self) -> None:
        levels = {r["Id"]: r for r in rows("levels")}
        warps = {r["Id"] for r in rows("lvlwarp") if r["Id"]}
        bad, read = [], 0
        for preset in rows("lvlprest"):
            level = levels.get(preset["LevelId"])
            if level is None or preset["LevelId"] == "0":
                continue
            for name in (preset[f"File{i}"] for i in range(1, 7)):
                path = GLOBAL / "tiles" / name
                if name in ("", "0") or not path.is_file():  # the game's own map
                    continue
                read += 1
                for x, y, style in exit_tiles(path.read_bytes()):
                    # KillEdge: the game never reads the column and the row past the level's size
                    past = preset["KillEdge"] == "1" and (x >= int(level["SizeX"]) or y >= int(level["SizeY"]))
                    if not past and level[f"Warp{style}"] not in warps:
                        bad.append(f"level {level['Id']} {name} ({x}, {y}): Warp{style} is {level[f'Warp{style}']}")
        self.assertGreater(read, 100)
        self.assertEqual(bad, [])


if __name__ == "__main__":
    unittest.main()
