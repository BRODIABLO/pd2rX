"""The loader must select the matching bare, half and full helmet meshes after a sync."""

from pathlib import Path
import struct
import sys
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from model_lod_records import fnv1a, lod_entries  # noqa: E402

# Each pair covers a Granny payload (after the 104-byte header) and just its ordered
# mesh records. Other models can change freely. Recheck bare geometry and fit before
# updating a pair when replacing a head.
FITTED_LODS = {
    "amazon": [
        (0x6EB7C353, 0xE6DE422F), (0xF7B445D8, 0x6C87F198), (0x02C27899, 0x3991B098),
        (0xFB045CF1, 0xD493C96D), (0x7CA00A67, 0x96EE1DD6),
    ],
    "druid": [
        (0x63F885EA, 0xB0586417), (0xCB9F25C9, 0xA7A3CF28), (0xA1F07149, 0x69076A77),
        (0xF2AC5506, 0x7BBA1E93), (0xBEAE8F14, 0x55BECAD4),
    ],
}


class HelmetLayers(unittest.TestCase):
    def test_render_layers_and_files_match_the_verified_fit(self):
        files = ROOT / "files"
        catalog = lod_entries((files / "data/hd/model_lod_desc.bin").read_bytes())
        for hero, expected in FITTED_LODS.items():
            base = f"data/hd/character/player/{hero}/head"
            bounds, count, kind, lods = catalog[fnv1a(base + ".model")]
            self.assertEqual((bounds[24], count, kind), (0x3E, 5, 512))
            for level, (flipbook, meshes) in enumerate(lods):
                with self.subTest(hero=hero, level=level):
                    self.assertFalse(flipbook)
                    # Each face must follow the hair layer. A layer-1 face would
                    # remain visible underneath both equipped variants.
                    slots = [struct.unpack_from("<IHH", record, 24) for record in meshes]
                    for palette in ([30] if hero == "amazon" else [34, 22]):
                        layers = [layer for layer, bones, fmt in slots if bones == palette and fmt == 4]
                        self.assertCountEqual(layers, [32, 64, 128])
                    data = (files / f"{base}_lod{level}.model").read_bytes()
                    crc = zlib.crc32(data[104:])
                    self.assertEqual(struct.unpack_from("<I", data, 40)[0], crc)
                    self.assertEqual((crc, zlib.crc32(b"".join(meshes))), expected[level])
