"""Monsters and clear path of every native map (BRODIABLO/Diablo#1798), from the preset layouts and the tables.

Writes the table of docs/features/map-clear-sizes.md, which also describes the model and its error.

    py -3.12 tools/map_clear_sizes.py --game "C:/.../Diablo II Resurrected" [--check]

--game: a D2R install. Its stock .dt1 tiles are read from its CASC storage (read only) with the toolkit's
modkit/casc.py (set MODKIT_CASCLIB when the DLL is elsewhere). No game file is written or committed. --check writes
nothing and exits 1 when the committed table is out of date.
"""
from __future__ import annotations

import argparse
import re
import struct
import sys
from pathlib import Path

from map_immunities import DATA, EXCEL, MAPS, ROOT, _rows, ds1_objects
from native_map_rooms import MIN_AREA, NO_WALK, ROOM, dt1_blocks
from pd2_25d_stage import hidden_floor
from pd2_blank_tiles import HIDDEN

DOC = ROOT / "docs/features/map-clear-sizes.md"
BEGIN, END = "<!-- table: tools/map_clear_sizes.py -->", "<!-- end of table -->"
UNIQUE_PACK = 1 + 4.5   # a unique and 3 to 6 minions
CHAMPION_PACK = 3.0     # 2 to 4 champions
CHAMPION_SHARE = 0.2    # assumed share of the boss packs that are champions
ONE_LEADER = ("fallen1", "scarab1")   # BaseId of the classes whose MinGrp and MaxGrp the game ignores
CHAMPIONS = 3           # MonUMin and MonUMax count boss monsters: a unique pack holds one, a champion pack each champion

# D2MOO DRLGLOGIC_SetTileGridFlags: what the fill does on a wall cell, by the class of the cell's orientation and the
# side it came from (none, west, north, east, south): 1 take the cell, 2/4/8/16 go on east/south/west/north, 32 step
# to the south-east cell. UNKEPT is what the game reads for orientations of class -1, before the table's start.
WALL_FILL = (23, 0, 5, 21, 17, 15, 3, 0, 9, 7, 39, 0, 0, 5, 3, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31)
UNKEPT = (-1, 0, 0, -1, 0)
FILL_CLASS = (-1, 0, 1, 2, 2, 0, 1, 3, 0, 1, 0, 1, 4, -1, 4, 0, 0, 0, 0, 0)
STEPS = ((2, 1, 0, 0, 2), (4, 0, 1, 1, 3), (8, -1, 0, 2, 0), (16, 0, -1, 3, 1))   # flag, dx, dy, side, not from


def ds1_layers(data: bytes) -> tuple:
    """(width, height, [(wall cells, orientation cells)], [floor cells]) of a .ds1, every grid in row order."""
    o = 0

    def i32():
        nonlocal o
        o += 4
        return struct.unpack_from("<i", data, o - 4)[0]

    version, width, height = i32(), i32() + 1, i32() + 1
    if version >= 8:
        i32()
    if version >= 10:
        i32()
    if version >= 3:
        for _ in range(i32()):
            o = data.index(b"\0", o) + 1
    if 9 <= version <= 13:
        o += 8
    walls = i32() if version >= 4 else 1
    floors = i32() if version >= 16 else 1
    n = width * height
    grids = [struct.unpack_from(f"<{n}I", data, o + i * n * 4) for i in range(2 * walls + floors)]
    return width, height, [(grids[2 * j], grids[2 * j + 1]) for j in range(walls)], grids[2 * walls:]


def fill(region: dict, seed: tuple, number: int, size: tuple, walls: set, orientations: dict) -> None:
    """Marks `number` on the cells of one spawn region, as D2MOO's DRLGLOGIC_SetTileGridFlags walks them."""
    todo = [(*seed, -1)]
    while todo:
        x, y, side = todo.pop()
        while 0 <= x < size[0] and 0 <= y < size[1] and (x, y) not in region:
            if (x, y) not in walls:
                region[(x, y)] = number
                todo += [(x + dx, y + dy, to) for _flag, dx, dy, to, _from in reversed(STEPS)]
                break
            kind = FILL_CLASS[orientations[(x, y)]] if orientations[(x, y)] < len(FILL_CLASS) else 0
            flags = WALL_FILL[side + 1 + 5 * kind] if kind >= 0 else UNKEPT[side + 1]
            if flags & 1:
                region[(x, y)] = number
            todo += [(x + dx, y + dy, to) for flag, dx, dy, to, back in reversed(STEPS) if flags & flag and side != back]
            if not flags & 32:
                break
            x, y, side = x + 1, y + 1, -1


def roll_boxes(data: bytes) -> dict:
    """{(column, row): [(left, top, right, bottom) in sub-tiles]} of a `Logicals` 1 .ds1: the rectangles the game rolls
    packs in. Walls cut each room into regions, a region whose first cell has a blank floor is left out, and every region
    is covered by rectangles (D2MOO DrlgDrlgLogic.cpp). The walls that cut are those of the first wall layer: see the
    record for why."""
    width, height, walls, floors = ds1_layers(data)
    cut, orientation, floor = *walls[0], floors[0]
    out = {}
    for row in range((height - 2) // ROOM + 1):
        for column in range((width - 2) // ROOM + 1):
            left, top = column * ROOM, row * ROOM
            inside = min(ROOM, width - 1 - left), min(ROOM, height - 1 - top)
            size = inside[0] + 1, inside[1] + 1   # the game's grid also holds the next room's first column and row
            cells = [(x, y) for y in range(size[1]) for x in range(size[0])]
            at = {(x, y): (top + y) * width + left + x for x, y in cells}
            blocked = {c for c in cells if cut[at[c]] and not cut[at[c]] & HIDDEN
                       and orientation[at[c]] & 0xFF not in (10, 11, 15)}   # special tiles and roofs
            orientations = {c: orientation[at[c]] & 0xFF for c in cells}
            region, blank, number = {}, set(), 0
            for c in cells:
                if c not in region:
                    number += 1
                    value = floor[at[c]]
                    if value & HIDDEN or ((value >> 20) & 0x3F, (value >> 18) & 3) == (30, 0):
                        blank.add(number)
                    fill(region, c, number, size, blocked, orientations)
            done, boxes = set(), []
            for x, y in cells:
                if (x, y) in done:
                    continue
                mine = region.get((x, y), 0)

                def free(cell):
                    return region.get(cell, 0) == mine and cell not in done

                right, bottom = x, y
                while right < size[0] and free((right, y)):
                    right += 1
                while bottom < size[1] and all(free((i, bottom)) for i in range(x, right)):
                    bottom += 1
                done.update((i, j) for i in range(x, right) for j in range(y, bottom))
                if mine and mine not in blank and x < inside[0] and y < inside[1]:
                    boxes.append(((left + x) * 5, (top + y) * 5, (left + min(right, inside[0])) * 5,
                                  (top + min(bottom, inside[1])) * 5))
            out[(column, row)] = boxes
    return out


def layout(data: bytes, blocks: dict) -> tuple:
    """(width, height, drawn floor cells, walkable sub-tiles) of a .ds1: both grids in row order, the second 5 x 5 per
    cell. The walk rule is native_map_rooms.ds1_rooms'; areas smaller than a room are left out."""
    width, height, walls, floors = ds1_layers(data)
    n = width * height
    floor, blocked = [False] * n, [0] * n
    for cells, orientations in walls:
        for i, (c, oc) in enumerate(zip(cells, orientations)):
            if c and not c & HIDDEN:
                blocked[i] |= blocks.get((oc & 0xFF, (c >> 20) & 0x3F, (c >> 8) & 0x3F), 0)
    for cells in floors:
        for i, c in enumerate(cells):
            if c and not c & HIDDEN and not hidden_floor(c):
                key = (0, (c >> 20) & 0x3F, (c >> 8) & 0x3F)
                floor[i] = floor[i] or key in blocks
                blocked[i] |= blocks.get(key, 0) | ((1 << 25) - 1 if c & NO_WALK else 0)
    sw = width * 5
    free = bytearray(sw * height * 5)
    for i in range(n):
        if floor[i]:
            cx, cy = i % width, i // width
            for s in range(25):
                if not blocked[i] >> s & 1:
                    free[(cy * 5 + 4 - s // 5) * sw + cx * 5 + s % 5] = 1
    areas = list(walk_areas(sw, free))
    least = min(MIN_AREA, max(map(len, areas), default=0))
    for area in areas:
        if len(area) < least:
            for at in area:
                free[at] = 0
    return width, height, floor, free


def walk_areas(sw: int, free: bytearray):
    """The walkable parts that no walk joins, each a list of sub-tile indices."""
    seen = bytearray(len(free))
    for start in range(len(free)):
        if not free[start] or seen[start]:
            continue
        seen[start], area = 1, [start]
        for at in area:   # grows while it is read
            for nb in neighbours(at, sw, len(free)):
                if free[nb] and not seen[nb]:
                    seen[nb] = 1
                    area.append(nb)
        yield area


def neighbours(at: int, sw: int, size: int):
    x = at % sw
    if at >= sw:
        yield at - sw
    if at + sw < size:
        yield at + sw
    if x:
        yield at - 1
    if x + 1 < sw:
        yield at + 1


def room_walk(width: int, floor: list, free: bytearray) -> dict:
    """{(column, row): (drawn floor cells, walkable sub-tiles [indices])} of the rooms holding a walkable area."""
    sw, rooms = width * 5, {}
    for at, f in enumerate(free):
        if f:
            key = (at % sw // (5 * ROOM), at // sw // (5 * ROOM))
            rooms.setdefault(key, []).append(at)
    cells = {}
    for i, f in enumerate(floor):
        if f:
            key = (i % width // ROOM, i // width // ROOM)
            cells[key] = cells.get(key, 0) + 1
    return {key: (cells[key], tiles) for key, tiles in rooms.items()}


def expected_packs(width: int, height: int, rooms: dict, density: int, boxes: dict = None,
                   free: bytearray = None) -> float:
    """Expected monster packs of a full clear, as D2GAME_PopulateRoom rolls them: one roll per 3 x 3 sub-tiles of each
    room's spawn rectangles (the whole room, or with lvlprest Logicals its roll_boxes), each spawning with MonDen + 1 in
    100000, at a free point found in 20 random tries. `free` is the walk grid, needed with `boxes`."""
    packs = 0.0
    for (column, row), (_cells, tiles) in rooms.items():
        if boxes is None:
            w, h = min(ROOM, width - column * ROOM) * 5, min(ROOM, height - row * ROOM) * 5
            found = [((w // 3) * (h // 3), len(tiles) / (w * h))]
        else:
            found = []
            for left, top, right, bottom in boxes.get((column, row), []):
                points = (right - left - 1) * (bottom - top - 1)   # the game draws no point on the rectangle's edge
                walkable = sum(sum(free[y * width * 5 + left + 1:y * width * 5 + right]) for y in range(top + 1, bottom))
                found.append(((right - left) // 3 * ((bottom - top) // 3), walkable / points))
        for trials, share in found:
            packs += trials * (density + 1) / 100000 * (1 - (1 - min(1.0, share)) ** 20)
    return packs


def pack_size(row: dict, monstats: dict) -> float:
    """Expected monsters of one normal pack of a nmon row: a group of MinGrp to MaxGrp, each of whose members then rolls
    its own party of minions. The populator makes a single leader of the ONE_LEADER classes."""
    mon = monstats[row]

    def middle(low, high):
        return (int(mon[low] or 0) + int(mon[high] or 0)) / 2
    group = 1 if mon["BaseId"] in ONE_LEADER else middle("MinGrp", "MaxGrp")
    party = middle("PartyMin", "PartyMax") if mon["minion1"] else 0
    return group * (1 + party) * (int(mon["sparsePopulate"] or 0) or 100) / 100


def random_monsters(level: dict, packs: float, monstats: dict) -> float:
    """Expected monsters of a level's random packs: the Rarity-weighted mean pack of its nmon pool (the game picks NumMon
    of them uniformly). MonUMin to MonUMax boss monsters turn that many packs less into unique or champion packs."""
    pool = [level[f"nmon{i}"] for i in range(1, 26) if level.get(f"nmon{i}")]
    pool = [m for m in pool if monstats[m]["isSpawn"] == "1"]
    weights = [int(monstats[m]["Rarity"] or 0) for m in pool]
    if not int(level["NumMon"] or 0) or not sum(weights):
        return 0.0
    normal = sum(w * pack_size(m, monstats) for m, w in zip(pool, weights)) / sum(weights)
    low, high = int(level["MonUMin(H)"] or 0), int(level["MonUMax(H)"] or 0)
    bosses = min(high, low + 0.06 * max(0.0, packs - low))
    boss = min(packs, bosses / (CHAMPION_SHARE * CHAMPIONS + 1 - CHAMPION_SHARE))
    boss_size = CHAMPION_SHARE * CHAMPION_PACK + (1 - CHAMPION_SHARE) * UNIQUE_PACK
    return (packs - boss) * normal + boss * boss_size


def placed_monsters(ids: list, places: list, monstats: dict, supers: dict) -> float:
    """Expected monsters of a DS1's monster objects, by their monpreset Place."""
    total = 0.0
    for i in ids:
        place = places[i] if 0 <= i < len(places) else ""
        if place in supers:
            boss = supers[place]
            total += 1 + (int(boss["MinGrp"] or 0) + int(boss["MaxGrp"] or 0)) / 2
        elif place == "place_champion":
            total += CHAMPION_PACK
        elif place == "place_unique_pack":
            total += UNIQUE_PACK
        elif place in monstats and monstats[place]["npc"] != "1" and monstats[place]["killable"] == "1":
            total += pack_size(place, monstats) if place.startswith("place_") else 1
        elif match := re.fullmatch(r"place_group(\d+)", place):
            total += int(match[1])
        elif place.startswith("place_") and place != "place_nothing":
            total += 1   # one monster per place_ object, such as place_reanimateddead
    return total


def path_length(width: int, free: bytearray, rooms: dict) -> tuple:
    """(tiles, separate areas): the minimum spanning tree that joins one walkable point of every walkable room, by walking
    distance. A multi-source breadth-first search finds it (Mehlhorn): each pair of neighbouring regions gives an edge."""
    sw = width * 5
    dist, owner, todo = {}, {}, []
    for n, (_key, (_cells, tiles)) in enumerate(sorted(rooms.items())):
        x = sum(at % sw for at in tiles) / len(tiles)
        y = sum(at // sw for at in tiles) / len(tiles)
        start = min(tiles, key=lambda at: (abs(at % sw - x) + abs(at // sw - y), at))
        dist[start], owner[start] = 0, n
        todo.append(start)
    edges = {}
    for at in todo:
        for nb in neighbours(at, sw, len(free)):
            if not free[nb]:
                continue
            if nb not in owner:
                dist[nb], owner[nb] = dist[at] + 1, owner[at]
                todo.append(nb)
            elif owner[nb] != owner[at]:
                pair = (min(owner[at], owner[nb]), max(owner[at], owner[nb]))
                length = dist[at] + dist[nb] + 1
                edges[pair] = min(length, edges.get(pair, length))
    parent = list(range(len(rooms)))

    def root(i):
        while parent[i] != i:
            parent[i] = i = parent[parent[i]]
        return i

    total = 0
    for length, a, b in sorted((length, a, b) for (a, b), length in edges.items()):
        a, b = root(a), root(b)
        if a != b:
            parent[a] = b
            total += length
    return total / 5, sum(1 for _ in walk_areas(sw, free))   # two parts may share every room: count the grid


def table(stock) -> list:
    """[(map code, map name, [monsters per layout], [path tiles per layout], [separate areas per layout])], a map of
    several levels summed by taking each level's mean, lowest and highest layout; `stock` returns a game tile's bytes or
    None."""
    tiles = DATA / "global/tiles"
    levels = {r["Id"]: r for r in _rows(EXCEL / "levels.txt")}
    types = {r["Id"]: r for r in _rows(EXCEL / "lvltypes.txt")}
    prests = _rows(EXCEL / "lvlprest.txt")
    monstats = {r["Id"]: r for r in _rows(EXCEL / "monstats.txt")}
    supers = {r["Superunique"]: r for r in _rows(EXCEL / "superuniques.txt")}
    places: dict = {}
    for r in _rows(EXCEL / "monpreset.txt"):
        places.setdefault(int(r["Act"] or 0), []).append(r["Place"])
    multi = {int(entry): [int(n) for n in more.split(",")] for entry, more in
             re.findall(r"\{(\d+), \{([\d, ]+)\}\}", (MAPS / "native_area.h").read_text("utf-8"))}
    dt1s: dict = {}

    def dt1(name: str) -> dict:
        if name not in dt1s:
            data = stock(name)   # D2R reads CASC first
            if data is None:
                data = (tiles / name).read_bytes()
            dt1s[name] = {}
            dt1_blocks(data, dt1s[name])
        return dt1s[name]

    def level_layouts(level_id: int) -> list:
        level = levels[str(level_id)]
        prest = next(r for r in prests if r["LevelId"] == str(level_id))
        row, blocks = types[level["LevelType"]], {}
        for i in range(1, 33):
            name = row[f"File {i}"].replace("\\", "/").lower()
            if int(prest["Dt1Mask"]) >> (i - 1) & 1 and name not in ("0", ""):
                for key, bits in dt1(name).items():
                    blocks[key] = blocks.get(key, 0) | bits
        out = []
        for k in range(1, int(prest["Files"]) + 1):
            path = tiles / prest[f"File{k}"].lower()
            width, height, floor, free = layout(path.read_bytes(), blocks)
            rooms = room_walk(width, floor, free)
            boxes = roll_boxes(path.read_bytes()) if prest["Logicals"] == "1" else None
            packs = expected_packs(width, height, rooms, int(level["MonDen(H)"] or 0), boxes, free)
            ids = [i for kind, i in ds1_objects(path)[1] if kind == 1]
            monsters = random_monsters(level, packs, monstats) if level["MonDen(H)"] else 0.0
            monsters += placed_monsters(ids, places[int(level["Act"]) + 1], monstats, supers)
            out.append((monsters, *path_length(width, free, rooms)))
        return out

    out = []
    for item in _rows(EXCEL / "misc.txt"):
        if re.fullmatch(r"m\d\d", item["code"]):
            entry = int(item["len"])
            parts = [level_layouts(n) for n in (entry, *multi.get(entry, []))]
            monsters, path, areas = ([sum(pick(v[c] for v in p) for p in parts)
                                      for pick in (min, lambda v: mean(v), max)] for c in range(3))
            out.append((item["code"], levels[str(entry)]["LevelName"], max(len(p) for p in parts), len(parts),
                        monsters, path, areas))
            print(f"{item['code']}: {monsters[1]:.0f} monsters, {path[1]:.0f} tiles", flush=True)
    return out


def mean(values) -> float:
    values = list(values)
    return sum(values) / len(values)


def render(rows: list) -> str:
    lines = [BEGIN, "",
             "| Map | Level name | Levels | Layouts | Monsters | Range | Path tiles | Range | Separate areas |",
             "| --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
    for code, name, layouts, count, monsters, path, areas in rows:
        parts = f"{areas[0]}" if areas[0] == areas[2] else f"{areas[0]}-{areas[2]}"
        lines.append(f"| {code} | {name} | {count} | {layouts} | {monsters[1]:.0f} | {monsters[0]:.0f}-{monsters[2]:.0f} "
                     f"| {path[1]:.0f} | {path[0]:.0f}-{path[2]:.0f} | {parts} |")
    return "\n".join([*lines, "", END])


def game_reader(game: Path):
    """`name -> bytes or None` over the install's data/global/tiles, through the toolkit's CascLib reader."""
    from pd2_table import toolkit
    sys.path.insert(0, str(Path(toolkit(ROOT)) / "modkit"))
    import casc

    storage = casc.Storage(game)

    def read(name: str):
        try:
            return storage.read(f"data:data/global/tiles/{name}")
        except FileNotFoundError:
            return None
    return read


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--game", type=Path, required=True)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args(argv)
    old = DOC.read_bytes().decode("utf-8")
    nl = "\r\n" if "\r\n" in old else "\n"
    text = old.replace("\r\n", "\n")
    before, after = text.index(BEGIN), text.index(END) + len(END)
    new = (text[:before] + render(table(game_reader(a.game))) + text[after:]).replace("\n", nl)
    if a.check:
        if new != old:
            print("out of date:", DOC.relative_to(ROOT))
        return int(new != old)
    DOC.write_bytes(new.encode("utf-8"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
