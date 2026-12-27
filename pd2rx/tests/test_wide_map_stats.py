"""BRODIABLO/Diablo#1800: the wide rows new maps roll their player penalties on (pd2rx/docs/wide-map-stats.md)."""
import csv
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

# wide stat -> (old stat, row id, new minimum, the old row's minimum)
WIDE = {"map_play_ias_wide": ("map_play_fasterattackrate", 673, -200, -20),
        "map_play_fcr_wide": ("map_play_fastercastrate", 674, -200, -20),
        "map_play_ac%_wide": ("map_play_ac%", 675, -500, -60)}
# the lowest and highest roll a new map reaches: T3/T4 corruption -35 plus the Ear's -10, Outer Void's +60; the
# "of Disintegration" suffix -75
ROLLS = {"map_play_ias_wide": (-45, 60), "map_play_fcr_wide": (-45, 60), "map_play_ac%_wide": (-75, -40)}
PROPERTIES = ("map-play-ac%", "map-play-fasterattackrate", "map-play-fastercastrate", "map-play-swing-cast",
              "map-play-speed-all")
# the columns a wide row may differ in from its old one
WIDENED = {"Stat", "*ID", "Send Bits", "Save Bits", "Save Add", "1.09-Save Bits", "1.09-Save Add", "dgrp"}


def table(name):
    with open(ROOT / "files/data/global/excel" / name, newline="", encoding="latin-1") as f:
        rows = list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))
    return [r for r in rows if next(iter(r.values())) != "Expansion"]


def held(row, value):
    """What a save keeps: value + Save Add in Save Bits bits. The game stores a value outside as the maximum."""
    add, top = int(row["Save Add"]), (1 << int(row["Save Bits"])) - 1
    return (value + add if 0 <= value + add <= top else top) - add


class WideMapStats(unittest.TestCase):
    def setUp(self):
        rows = table("itemstatcost.txt")
        self.ids = {r["Stat"]: i for i, r in enumerate(rows)}
        self.rows = {r["Stat"]: r for r in rows}

    def test_every_range_end_survives_the_save(self):
        for name, (old, _, low, old_low) in WIDE.items():
            row = self.rows[name]
            top = (1 << int(row["Save Bits"])) - 1 - int(row["Save Add"])
            for value in (low, top, old_low - 1, *ROLLS[name]):
                self.assertEqual(held(row, value), value, (name, value))
            self.assertEqual(held(row, low - 1), top, "below the minimum a value is the maximum, not a penalty")
            self.assertEqual(held(self.rows[old], old_low - 1), held(self.rows[old], 1 << 20), "the old row's fault")
            # the value sent to a client, signed
            sent = 1 << int(row["Send Bits"]) - 1
            self.assertTrue(-sent <= ROLLS[name][0] and ROLLS[name][1] < sent, name)

    def test_the_wide_rows_are_the_old_ones_but_for_range_and_group(self):
        for name, (old, stat, _, _) in WIDE.items():
            row, was = self.rows[name], self.rows[old]
            self.assertEqual((self.ids[name], row["*ID"]), (stat, str(stat)))
            self.assertEqual({c for c in row if row[c] != was[c]} - WIDENED, set(), name)
        # a group line needs every stat of its group on the item: old and wide rows group apart
        speed = ("map_play_ias_wide", "map_play_fcr_wide")
        group = {r["dgrp"] for r in (self.rows[s] for s in speed)}
        self.assertEqual(len(group), 1)
        self.assertEqual({s for s, r in self.rows.items() if r["dgrp"] in group}, set(speed))

    def test_the_old_rows_keep_their_save_format(self):
        for stat, bits, add in (("map_play_fasterattackrate", "7", "20"), ("map_play_fastercastrate", "7", "20"),
                                ("map_play_ac%", "14", "60")):
            self.assertEqual((self.rows[stat]["Save Bits"], self.rows[stat]["Save Add"]), (bits, add))

    def test_the_properties_write_only_the_wide_stats(self):
        old = {was for was, _, _, _ in WIDE.values()}
        for row in table("properties.txt"):
            stats = {row[f"stat{i}"] for i in range(1, 8)}
            self.assertEqual(stats & old, set(), row["code"])
            if row["code"] in PROPERTIES:
                self.assertTrue(stats & set(WIDE), row["code"])

    def test_an_item_saves_a_stat_above_511(self):
        """The toolkit's version-6 item codec: a 16-bit stat id, then the row's Save Bits."""
        try:
            import pd2_table
            sys.path.insert(0, str(pd2_table.toolkit(ROOT)))
            from modkit import save_items
        except (ImportError, SystemExit) as error:
            self.skipTest(f"no toolkit: {error}")
        tables = save_items.Tables(ROOT / "files/data/global/excel")
        props = [[stat, None, ROLLS[name][0]] for name, (_, stat, _, _) in WIDE.items()]
        out = save_items._Out()
        save_items._write_list(tables, out, props)
        self.assertEqual(save_items._read_list(tables, save_items._Bits(out.bytes(), 0)), props)


if __name__ == "__main__":
    unittest.main()
