"""PD2's levels Teleport 3 needs no blocker check on the native maps (#3177).

PD2's 3 refuses a teleport past a blocker_teleport_* object (teleport core 0x1036cd20). Those objects come only from Act 1
object presets 137-139 (PD2's patched D2Common preset table, docs/pd2/patch-table/records-outside-range-3.md, record 29),
and of the Act 1 DS1s only the cut Monastery Map's places them. The native Teleport 3 levels keep D2R's Teleport 1, which plays the same.
"""
import csv
import os
import struct
import unittest
from pathlib import Path

from data_tables import committed_csv_rows

ROOT = Path(__file__).resolve().parents[2]
LEVELS = {189: "Realm of Terror", 194: "Sanctuary Of Sin Map", 212: "Imperial Boss Map"}
# PD2's DS1s of those levels (lvlprest File1-6)
DS1S = ("RealmOfTorment1", "RealmOfTorment2", "RealmOfTorment3", "SanctuaryOfSin", "SanctuaryOfSinV2",
        "SanctuaryOfSinV3", "ImperialPalaceBossRoom")
BLOCKER_PRESETS = {137, 138, 139}  # Act 1 slots of blocker_teleport_xy, _x, _y


def presets(path: Path) -> set[int]:
    """The object preset ids a version 18 DS1 places (in any act: stricter than Act 1 only)."""
    data = path.read_bytes()
    ver, w, h, _act, tag, files = struct.unpack_from("<6i", data)
    assert ver == 18, f"{path.name}: DS1 version {ver}"
    pos = 24
    for _ in range(files):
        pos = data.index(b"\0", pos) + 1
    walls, floors = struct.unpack_from("<2i", data, pos)
    pos += 8 + (walls * 2 + floors + 1 + (tag in (1, 2))) * (w + 1) * (h + 1) * 4
    count = struct.unpack_from("<i", data, pos)[0]
    objects = (struct.unpack_from("<2i", data, pos + 4 + i * 20) for i in range(count))
    return {oid for kind, oid in objects if kind == 2}


class TeleportBlockers(unittest.TestCase):
    def test_levels_keep_teleport_1(self):
        rows = committed_csv_rows("levels", quoting=csv.QUOTE_NONE)
        by_id = {r["Id"]: r for r in rows}
        by_name = {r["Name"]: r for r in rows}
        for level, name in LEVELS.items():
            self.assertIs(by_id[str(level)], by_name[name], name)
            self.assertEqual(by_name[name]["Teleport"], "1", name)
        # Duriel's lair keeps PD2 mode 2, and the cut Monastery Map uses D2R mode 1.
        for name, mode in (("Act 2 - Duriel's Lair", "2"), ("Monastery Map", "1")):
            self.assertEqual(by_name[name]["Teleport"], mode, name)

    def test_only_the_monastery_map_places_blockers(self):
        s14 = Path(os.environ.get("PD2R_S14") or ROOT.parent / "pd2-data/s14-alliance")
        maps = s14 / "extract/pd2maps/data/global/tiles/expansion/map"
        if not (maps / "Monastery.ds1").exists():
            self.skipTest("no PD2 s14-alliance map extract (PD2R_S14)")
        self.assertTrue(presets(maps / "Monastery.ds1") & BLOCKER_PRESETS)  # the parser finds them where they are
        for name in DS1S:
            self.assertFalse(presets(maps / f"{name}.ds1") & BLOCKER_PRESETS, name)


if __name__ == "__main__":
    unittest.main()
