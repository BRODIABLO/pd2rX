"""Monsters and clear path of every native map (BRODIABLO/Diablo#1798), from the preset layouts and the tables.

Writes the table of docs/features/map-clear-sizes.md, which also describes the model and its error.

    py -3.12 tools/map_clear_sizes.py --game "C:/.../Diablo II Resurrected" [--check]

--game: a D2R install. Its stock .dt1 tiles and objpreset.txt are read from its CASC storage (read only) with the
toolkit's modkit/casc.py (set MODKIT_CASCLIB when the DLL is elsewhere). No game file is written or committed. --check writes
nothing and exits 1 when the committed table is out of date.
"""
from __future__ import annotations

import argparse
import csv
import io
import re
import struct
import sys
from pathlib import Path
from typing import NamedTuple

from map_immunities import DATA, EXCEL, MAPS, ROOT, _rows, ds1_objects
from native_map_rooms import MIN_AREA, NO_WALK, ROOM, dt1_blocks
from pd2_25d_stage import hidden_floor
from pd2_blank_tiles import HIDDEN

DOC = ROOT / "docs/features/map-clear-sizes.md"
BEGIN, END = "<!-- table: tools/map_clear_sizes.py -->", "<!-- end of table -->"
UNIQUE_MINIONS = 4.5    # a unique has 3 to 6
HELL = 2                # the difficulty, which the game adds to a superunique's MinGrp and MaxGrp
CHAMPION_PACK = 3.0     # 2 to 4 champions
CHAMPION_SHARE = 0.2    # assumed share of the boss packs that are champions
ONE_LEADER = ("fallen1", "scarab1")   # BaseId of the classes whose MinGrp and MaxGrp the game ignores
WAYPOINT = 64           # objects.txt SubClass bit
CHAMPIONS = 3           # MonUMin and MonUMax count boss monsters: a unique pack holds one, a champion pack each champion


class Monsters(NamedTuple):
    """Expected monsters by what the game pays for them: the minions of a unique count like it, a normal pack's do not."""
    normal: float = 0.0
    champions: float = 0.0
    uniques: float = 0.0   # superuniques too
    minions: float = 0.0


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


def open_points(width: int, free: bytearray, size: int, refused: list, warp_dist: int) -> bytearray:
    """The sub-tiles the game accepts for a monster of `SizeX` size: its footprint (one sub-tile, a cross of 5 or a square
    of 9) is walkable, and their squared distance to every refused point is at least warp_dist."""
    sw = width * 5
    height = len(free) // sw
    around = {1: (), 2: ((1, 0), (-1, 0), (0, 1), (0, -1)),
              3: tuple((i, j) for i in (-1, 0, 1) for j in (-1, 0, 1) if i or j)}[size]
    found = bytearray(free)
    if around:
        for at, walkable in enumerate(free):
            if walkable:
                x, y = at % sw, at // sw
                found[at] = all(0 <= x + i < sw and 0 <= y + j < height and free[at + j * sw + i] for i, j in around)
    reach = int(warp_dist ** 0.5) + 1
    for a, b in refused:
        for y in range(max(0, b - reach), min(height, b + reach + 1)):
            for x in range(max(0, a - reach), min(sw, a + reach + 1)):
                if (x - a) ** 2 + (y - b) ** 2 < warp_dist:
                    found[y * sw + x] = 0
    return found


def expected_packs(width: int, height: int, rooms: dict, density: int, free: bytearray, boxes: dict = None,
                   footprints: dict = None, refused: list = (), warp_dist: int = 0) -> dict:
    """{SizeX: expected monster packs} of a full clear, as D2GAME_PopulateRoom rolls them: one roll per 3 x 3 sub-tiles of each
    room's spawn rectangles (the whole room, or with lvlprest Logicals its roll_boxes), each spawning with MonDen + 1 in
    100000, at an open point (open_points) found in 20 random tries. `footprints` weighs the sizes of the level's
    monsters (footprints), `refused` holds the arrival points (arrival_points) and `warp_dist` the level's WarpDist."""
    sizes = footprints or {1: 1}
    sw, total = width * 5, sum(sizes.values())
    packs = dict.fromkeys(sizes, 0.0)
    for size, weight in sizes.items():
        found = open_points(width, free, size, refused, warp_dist)
        for column, row in rooms:
            if boxes is None:
                w, h = min(ROOM, width - column * ROOM) * 5, min(ROOM, height - row * ROOM) * 5
                rects = [(column * ROOM * 5, row * ROOM * 5, column * ROOM * 5 + w, row * ROOM * 5 + h)]
            else:
                rects = boxes.get((column, row), [])
            for left, top, right, bottom in rects:
                points = (right - left - 1) * (bottom - top - 1)   # the game draws no point on the rectangle's edge
                share = sum(sum(found[y * sw + left + 1:y * sw + right]) for y in range(top + 1, bottom)) / points
                trials = (right - left) // 3 * ((bottom - top) // 3)
                packs[size] += weight / total * trials * (density + 1) / 100000 * (1 - (1 - share) ** 20)
    return packs


def size_of(row: dict, monstats2: dict) -> int:
    """The footprint size of a monstats row, 1 to 3."""
    return min(3, max(1, int(monstats2[row["MonStatsEx"]]["SizeX"] or 1)))


def footprints(level: dict, monstats: dict, monstats2: dict) -> dict:
    """{SizeX: summed Rarity} of the level's nmon pool."""
    out: dict = {}
    for i in range(1, 26):
        row = monstats.get(level.get(f"nmon{i}"))
        if row and row["isSpawn"] == "1":
            size = size_of(row, monstats2)
            out[size] = out.get(size, 0) + int(row["Rarity"] or 0)
    return out if sum(out.values()) else {1: 1}


def waypoint_ids(preset: list, objects: list) -> set:
    """{(act, id)} of the DS1 object ids that are waypoints: objpreset.txt rows whose class has the waypoint bit."""
    classes = {r["Class"] for r in objects if int(r["SubClass"] or 0) & WAYPOINT}
    return {(int(r["Act"]), int(r["Index"])) for r in preset if r["ObjectClass"] in classes}


def arrival_points(data: bytes, waypoints: set) -> list:
    """The points near which a version 18 DS1's waypoint keeps packs away, in sub-tiles: the waypoint's cell, which is a
    `Position` 0 level's arrival point, and the centre of its room (that the room counts as a warp room is inferred)."""
    version, width, height, act, tag, files = struct.unpack_from("<6i", data)
    if version != 18:
        raise ValueError(f"DS1 version {version}")
    at = 24
    for _ in range(files):
        at = data.index(b"\0", at) + 1
    walls, floors = struct.unpack_from("<2i", data, at)
    at += 8 + (walls * 2 + floors + 1 + (tag in (1, 2))) * (width + 1) * (height + 1) * 4
    out = set()
    for i in range(struct.unpack_from("<i", data, at)[0]):
        kind, ident, x, y = struct.unpack_from("<4i", data, at + 4 + i * 20)
        if kind == 2 and (act + 1, ident) in waypoints:
            out.add((x // 5 * 5, y // 5 * 5))
            out.add((x // (ROOM * 5) * ROOM * 5 + ROOM * 5 // 2, y // (ROOM * 5) * ROOM * 5 + ROOM * 5 // 2))
    return sorted(out)


def pack_size(row: dict, monstats: dict) -> float:
    """Expected monsters of one normal pack of a nmon row: a group of MinGrp to MaxGrp, each of whose members then rolls
    its own party of minions. The populator makes a single leader of the ONE_LEADER classes."""
    mon = monstats[row]

    def middle(low, high):
        return (int(mon[low] or 0) + int(mon[high] or 0)) / 2
    group = 1 if mon["BaseId"] in ONE_LEADER else middle("MinGrp", "MaxGrp")
    party = middle("PartyMin", "PartyMax") if mon["minion1"] else 0
    return group * (1 + party) * (int(mon["sparsePopulate"] or 0) or 100) / 100


def random_monsters(level: dict, packs_of_size: dict, monstats: dict, monstats2: dict) -> Monsters:
    """Expected monsters of a level's random packs: the Rarity-weighted mean pack of its nmon pool (the game picks NumMon
    of them uniformly), each row's Rarity cut by the share of its footprint size's packs that found
    room (`packs_of_size`, from expected_packs). MonUMin to MonUMax boss monsters turn that many packs less into unique or champion packs."""
    pool = [level[f"nmon{i}"] for i in range(1, 26) if level.get(f"nmon{i}")]
    pool = [m for m in pool if monstats[m]["isSpawn"] == "1"]
    rarity = [int(monstats[m]["Rarity"] or 0) for m in pool]
    drawn: dict = {}
    for m, w in zip(pool, rarity):
        drawn[size_of(monstats[m], monstats2)] = drawn.get(size_of(monstats[m], monstats2), 0) + w
    weights = [w * packs_of_size.get(size, 0) / drawn[size] if w else 0
               for m, w in zip(pool, rarity) for size in [size_of(monstats[m], monstats2)]]
    packs = sum(packs_of_size.values())
    if not int(level["NumMon"] or 0) or not sum(weights):
        return Monsters()
    normal = sum(w * pack_size(m, monstats) for m, w in zip(pool, weights)) / sum(weights)
    low, high = int(level["MonUMin(H)"] or 0), int(level["MonUMax(H)"] or 0)
    bosses = min(high, low + 0.06 * max(0.0, packs - low))
    boss = min(packs, bosses / (CHAMPION_SHARE * CHAMPIONS + 1 - CHAMPION_SHARE))
    unique = (1 - CHAMPION_SHARE) * boss
    return Monsters((packs - boss) * normal, CHAMPION_SHARE * boss * CHAMPION_PACK, unique, unique * UNIQUE_MINIONS)


def placed_monsters(ids: list, places: list, monstats: dict, supers: dict) -> Monsters:
    """Expected monsters of a DS1's monster objects, by their monpreset Place. A superunique without Stacks comes once."""
    normal, champions, uniques, minions = 0.0, 0.0, 0.0, 0.0
    made = set()
    for i in ids:
        place = places[i] if 0 <= i < len(places) else ""
        if place in supers:
            boss = supers[place]
            if place in made and boss["Stacks"] != "1":
                continue
            made.add(place)
            uniques += 1
            low, high = int(boss["MinGrp"] or 0), int(boss["MaxGrp"] or 0)
            minions += (low + high) / 2 + HELL if low and high else (low + high) / 2
        elif place == "place_champion":
            champions += CHAMPION_PACK
        elif place == "place_unique_pack":
            uniques += 1
            minions += UNIQUE_MINIONS
        elif place in monstats and monstats[place]["npc"] != "1" and monstats[place]["killable"] == "1":
            normal += pack_size(place, monstats) if place.startswith("place_") else 1
        elif match := re.fullmatch(r"place_group(\d+)", place):
            normal += int(match[1])
        elif place.startswith("place_") and place != "place_nothing":
            normal += 1   # one monster per place_ object, such as place_reanimateddead
    return Monsters(normal, champions, uniques, minions)


def preset_monsters(path: Path, places: dict, monstats: dict, supers: dict) -> Monsters:
    """Expected monsters a version 18 DS1 places. Their ids are monpreset rows of the act in the DS1's own header, which
    is not always the level's; `places` holds each act's `Place` values."""
    act, objects = ds1_objects(path)
    return placed_monsters([i for kind, i in objects if kind == 1], places.get(act + 1, []), monstats, supers)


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
    """[(map code, map name, layouts, levels, [monsters], [path tiles], [separate areas], arrival rule, (champions,
    uniques, unique's minions))], a map of
    several levels summed by taking each level's mean, lowest and highest layout; `stock` returns the bytes of a game
    file under data/global, or None. The arrival rule reads "yes", "no" or "partly": whether the levels that roll packs
    have a known arrival point."""
    tiles = DATA / "global/tiles"
    levels = {r["Id"]: r for r in _rows(EXCEL / "levels.txt")}
    types = {r["Id"]: r for r in _rows(EXCEL / "lvltypes.txt")}
    prests = _rows(EXCEL / "lvlprest.txt")
    monstats = {r["Id"]: r for r in _rows(EXCEL / "monstats.txt")}
    monstats2 = {r["Id"]: r for r in _rows(EXCEL / "monstats2.txt")}
    preset = stock("excel/objpreset.txt").decode("utf-8-sig")   # the mod ships none, so D2R reads the game's
    waypoints = waypoint_ids(list(csv.DictReader(io.StringIO(preset), delimiter="\t")), _rows(EXCEL / "objects.txt"))
    supers = {r["Superunique"]: r for r in _rows(EXCEL / "superuniques.txt")}
    places: dict = {}
    for r in _rows(EXCEL / "monpreset.txt"):
        places.setdefault(int(r["Act"] or 0), []).append(r["Place"])
    multi = {int(entry): [int(n) for n in more.split(",")] for entry, more in
             re.findall(r"\{(\d+), \{([\d, ]+)\}\}", (MAPS / "native_area.h").read_text("utf-8"))}
    dt1s: dict = {}

    def dt1(name: str) -> dict:
        if name not in dt1s:
            data = stock(f"tiles/{name}")   # D2R reads CASC first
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
        out, arrivals = [], set()
        sizes = footprints(level, monstats, monstats2)
        for k in range(1, int(prest["Files"]) + 1):
            path = tiles / prest[f"File{k}"].lower()
            width, height, floor, free = layout(path.read_bytes(), blocks)
            rooms = room_walk(width, floor, free)
            boxes = roll_boxes(path.read_bytes()) if prest["Logicals"] == "1" else None
            # Position 1 finds its arrival point by a tile search, which is not modelled.
            refused = arrival_points(path.read_bytes(), waypoints) if level["Position"] == "0" else []
            packs = expected_packs(width, height, rooms, int(level["MonDen(H)"] or 0), free, boxes, sizes, refused,
                                   int(level["WarpDist"] or 0))
            if int(level["MonDen(H)"] or 0) and int(level["NumMon"] or 0):
                arrivals.add(bool(refused))
            monsters = random_monsters(level, packs, monstats, monstats2) if level["MonDen(H)"] else Monsters()
            placed = preset_monsters(path, places, monstats, supers)
            counts = [a + b for a, b in zip(monsters, placed, strict=True)]
            out.append((sum(counts), *path_length(width, free, rooms), *counts[1:]))
        return out, arrivals

    out = []
    for item in _rows(EXCEL / "misc.txt"):
        if re.fullmatch(r"m\d\d", item["code"]):
            entry = int(item["len"])
            found = [level_layouts(n) for n in (entry, *multi.get(entry, []))]
            parts, arrivals = [layouts for layouts, _ in found], set().union(*(a for _, a in found))
            arrival = "partly" if len(arrivals) > 1 else "yes" if True in arrivals else "no"
            monsters, path, areas = ([sum(pick(v[c] for v in p) for p in parts)
                                      for pick in (min, lambda v: mean(v), max)] for c in range(3))
            elites = [sum(mean(v[c] for v in p) for p in parts) for c in (3, 4, 5)]
            out.append((item["code"], levels[str(entry)]["LevelName"], max(len(p) for p in parts), len(parts),
                        monsters, path, areas, arrival, elites))
            print(f"{item['code']}: {monsters[1]:.0f} monsters, {path[1]:.0f} tiles", flush=True)
    return out


def mean(values) -> float:
    values = list(values)
    return sum(values) / len(values)


def render(rows: list) -> str:
    lines = [BEGIN, "",
             "| Map | Level name | Levels | Layouts | Monsters | Range | Path tiles | Range | Separate areas "
             "| Arrival rule | Champions | Uniques | Unique minions |",
             "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
    for code, name, layouts, count, monsters, path, areas, arrival, elites in rows:
        parts = f"{areas[0]}" if areas[0] == areas[2] else f"{areas[0]}-{areas[2]}"
        lines.append(f"| {code} | {name} | {count} | {layouts} | {monsters[1]:.0f} | {monsters[0]:.0f}-{monsters[2]:.0f} "
                     f"| {path[1]:.0f} | {path[0]:.0f}-{path[2]:.0f} | {parts} "
                     f"| {arrival} | {elites[0]:.0f} | {elites[1]:.0f} | {elites[2]:.0f} |")
    return "\n".join([*lines, "", END])


def game_reader(game: Path):
    """`name -> bytes or None` over the install's data/global, through the toolkit's CascLib reader."""
    from pd2_table import toolkit
    sys.path.insert(0, str(Path(toolkit(ROOT)) / "modkit"))
    import casc

    storage = casc.Storage(game)

    def read(name: str):
        try:
            return storage.read(f"data:data/global/{name}")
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
