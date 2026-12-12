"""Maps keep their tier's icon paths and share the dropped scroll model."""
import json
import re
import struct
import unittest
from pathlib import Path

from data_tables import committed_csv_rows as rows

ROOT = Path(__file__).resolve().parents[2]
PD2 = ROOT / "files/data/hd/items/misc/pd2"
ICON_PREFIX = {"t1m": "white", "t2m": "gold", "t3m": "red", "t4m": "red", "t5m": "red"}
SPRITES = ROOT / "files/data/hd/global/ui/items/misc/pd2"
CLASSIC = ROOT / "files/data/global/items"
SPRITE_HEAD = struct.Struct("<4sHHIIIIIIII")


class MapIconTiers(unittest.TestCase):
    def test_icon_path_matches_tier(self):
        maps = {r["code"]: r for r in rows("misc") if re.fullmatch(r"m\d\d", r["code"])}
        items = {k: v["asset"] for e in json.loads((ROOT / "files/data/hd/items/items.json").read_text("utf-8")) for k, v in e.items() if k in maps}
        ice = (PD2 / "cartoicon_white_01.json").read_bytes()
        for code, row in maps.items():
            icon = row["invfile"]
            color = ICON_PREFIX[row["type"]]
            self.assertRegex(icon, rf"^cartoicon_{color}_\d\d$", code)
            self.assertEqual(items.get(code), "pd2/" + icon, code)
            self.assertEqual((PD2 / (icon + ".json")).read_bytes(), ice, code)
        self.assertEqual(len({r["invfile"] for r in maps.values()}), len(maps), "icons must be unique")

    def test_dungeon_and_unique_art_has_distinct_centered_sprites(self):
        maps = [r for r in rows("misc") if r["type"] in {"t4m", "t5m"}]
        self.assertEqual(len(maps), 11)
        for suffix, size in ((".sprite", 98), (".lowend.sprite", 49)):
            pictures = set()
            for row in maps:
                icon = row["invfile"]
                data = (SPRITES / (icon + suffix)).read_bytes()
                magic, version, frame_width, width, height, _, frames, _, _, length, channels = SPRITE_HEAD.unpack_from(data)
                self.assertEqual((magic, version, frame_width, width, height, frames, channels),
                                 (b"SpA1", 31, size, size, size, 1, 4), icon)
                pixels = data[SPRITE_HEAD.size:]
                self.assertEqual(len(pixels), length)
                self.assertEqual(length, size * size * 4)
                alpha = pixels[3::4]
                self.assertFalse(any(alpha[:size] + alpha[-size:] + alpha[::size] + alpha[size - 1::size]), icon)
                opaque = [i for i, a in enumerate(alpha) if a >= 128]
                self.assertTrue(opaque, icon)
                for axis in ([i % size for i in opaque], [i // size for i in opaque]):
                    self.assertLessEqual(abs(min(axis) + max(axis) - (size - 1)), 2, icon)
                pictures.add(pixels)
            self.assertEqual(len(pictures), len(maps))

    def test_dungeon_and_unique_art_has_distinct_classic_frames(self):
        pictures = set()
        for row in rows("misc"):
            if row["type"] in {"t4m", "t5m"}:
                icon = row["invfile"]
                data = (CLASSIC / (icon + ".dc6")).read_bytes()
                self.assertEqual(struct.unpack_from("<III", data, 16), (1, 1, 28), icon)
                self.assertEqual(struct.unpack_from("<5i", data, 28), (0, 28, 28, 0, 0), icon)
                pictures.add(data)
        self.assertEqual(len(pictures), 11)


if __name__ == "__main__":
    unittest.main()
