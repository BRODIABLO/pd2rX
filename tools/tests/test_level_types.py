"""PD2's map level types (#2370): lvltypes 36-47 hold PD2's 12 map types, levels name only those, and core-ui's automap
table answers each of them with cels D2R's atlas holds (a higher cel hangs the next save, #212). automap.txt keeps each
level type's rows in one block (#2561)."""
import re
import unittest
from pathlib import Path

from data_tables import committed_csv_rows as rows

ROOT = Path(__file__).resolve().parents[2]
HD_AUTOMAP = ROOT / "files" / "data" / "hd" / "global" / "ui" / "automap"


def strip_frames(n):
    return int.from_bytes((HD_AUTOMAP / f"default{n:02d}" / "tiles.sprite").read_bytes()[20:24], "little")


# D2R's strips Default00-13 hold 100 cels each; Default14 (cel 1499, #1601) and Default15 (PD2's 1500-1575, #2564) ship
CEL_MAX = 1400 + strip_frames(14) + strip_frames(15) - 1


class LevelTypes(unittest.TestCase):
    def test_types_run_on_to_47_and_levels_name_one(self):
        ids = [int(r["Id"]) for r in rows("lvltypes") if r["Id"].strip().isdigit()]
        self.assertEqual(ids[-12:], list(range(36, 48)))
        used = {int(r["LevelType"] or 0) for r in rows("levels") if r["Id"].isdigit()}
        self.assertEqual(used - set(ids), set())
        self.assertLessEqual(set(range(36, 48)), used)

    def test_automap_table_covers_each_type_with_atlas_cels(self):
        table = rows("d2rloader/core-ui/automap")
        self.assertEqual({int(r["LevelType"]) for r in table}, set(range(36, 48)))
        for r in table:
            n = int(r["CelCount"])
            self.assertIn(n, range(5), r)
            self.assertTrue(all(0 <= int(r[f"Cel{i}"]) <= CEL_MAX for i in range(1, n + 1)), r)

    def test_layout_lists_every_strip(self):
        # the map memory accepts cels below the listed strips' summed frames: an unlisted Default15 hangs the save (#274)
        layout = (ROOT / "files" / "data" / "global" / "ui" / "layouts" / "automaphd.json").read_text(encoding="utf-8")
        self.assertEqual(re.findall(r'"AUTOMAP/Default(\d\d)/Tiles"', layout), [f"{n:02d}" for n in range(16)])
        self.assertEqual((strip_frames(14), CEL_MAX), (100, 1575))

    def test_automap_rows_of_a_level_type_are_contiguous(self):
        # D2R's loader keeps only a type's last run of rows (#2561): a second block cuts the first off.
        names = [r["LevelName"] for r in rows("automap")]
        runs = [n for i, n in enumerate(names) if i == 0 or names[i - 1] != n]
        self.assertEqual(len(runs), len(set(runs)), [n for n in set(runs) if runs.count(n) > 1])

    def test_core_events_gates_exactly_the_map_type_levels(self):
        # native_open.h's MapTypeLevels stay closed without core-ui's automap hook: it must list every map level on 36+.
        # The uber levels (224 up, #2369) open from their key (uber_entry.cpp), never through native_open
        on_types = {int(r["Id"]) for r in rows("levels")
                    if r["Id"].isdigit() and int(r["LevelType"] or 0) >= 36 and int(r["Id"]) < 224}
        header = (ROOT / "plugin" / "core-events" / "maps" / "native_open.h").read_text()
        listed = re.search(r"MapTypeLevels\[\] = \{([^}]*)\}", header).group(1)
        self.assertEqual({int(x) for x in listed.split(",")}, on_types)


if __name__ == "__main__":
    unittest.main()
