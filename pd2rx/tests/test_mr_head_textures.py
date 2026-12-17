"""Check the actual player textures after a sync or a shared texture cache edit."""

import base64
import json
from pathlib import Path
import struct
import tomllib
import unittest

ROOT = Path(__file__).resolve().parents[2]


def mip(data, offset):
    """Both cache thumbnails and .texture files store offsets relative to the offset field."""
    size, distance = struct.unpack_from("<II", data, offset)
    start = offset + 4 + distance
    return data[start:start + size]


class CharacterHeadTextures(unittest.TestCase):
    def test_cache_matches_each_registered_texture(self):
        register = ROOT / "pd2rx/customizations/mr-character-assets.toml"
        entries = tomllib.loads(register.read_text(encoding="utf-8"))["change"]
        textures = [e["file"] for e in entries if e["file"].endswith(".texture")]
        self.assertEqual(len(textures), 15)
        cache = json.loads((ROOT / "files/data/hd/texture_desc_cache.json").read_bytes())
        by_name = {}
        for row in cache:
            by_name.setdefault(row["filename"].lower(), []).append(row)
        for path in textures:
            with self.subTest(texture=path):
                rows = by_name.get(path.removeprefix("files/").lower(), [])
                self.assertEqual(len(rows), 1)
                row = rows[0]
                data = (ROOT / path).read_bytes()
                fmt, width, height = struct.unpack_from("<III", data, 4)
                levels = struct.unpack_from("<I", data, 28)[0]
                self.assertEqual((fmt & 0xffff, width, height, levels),
                                 (row["format"], row["width"], row["height"], row["levels"]))
                self.assertEqual(levels, fmt >> 24)
                self.assertEqual(levels, max(width, height).bit_length())
                thumb = base64.b64decode(row["thumbnailBase64"], validate=True)
                first = row["thumbnailMip"]
                self.assertTrue(0 <= first < levels)
                self.assertEqual(struct.unpack_from("<I", thumb)[0], levels - first)
                for level in range(first, levels):
                    payload = mip(data, 36 + 8 * level)
                    # Each BC3 block stores a 4 by 4 region, even at the smallest mip.
                    self.assertEqual(len(payload), 16 * max(1, width >> (level + 2)) * max(1, height >> (level + 2)))
                    self.assertEqual(mip(thumb, 8 + 8 * (level - first)), payload)
