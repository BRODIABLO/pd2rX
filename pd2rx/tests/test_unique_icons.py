"""Tests for the uniques' HD inventory icons (pd2rx/tools/make_unique_icons.py, BRODIABLO/Diablo#1274).

Reads the committed art, sprites and uniques.json. Run: python -m unittest discover pd2rx/tests
"""

import json
import struct
import sys
import unittest
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import make_unique_icons as mui  # noqa: E402

HEAD = struct.Struct("<4sHHII")  # magic, version, frame width, width, height
SPRITE_HEAD = struct.Struct("<4sHHIIIIIIII")  # the full uncompressed (version 31) header, as modkit writes it


def sprite_size(path: Path) -> tuple[int, int]:
    magic, _, _, width, height = HEAD.unpack(path.read_bytes()[:HEAD.size])
    assert magic == b"SpA1", path
    return width, height


class Sprites:
    """The read_sprite half of modkit.images, for version 31 sprites, so the test needs no toolkit."""

    @staticmethod
    def read_sprite(path: Path):
        data = Path(path).read_bytes()
        magic, version, frame_w, width, height, _z, frames, _a, _b, _size, _four = SPRITE_HEAD.unpack_from(data)
        assert (magic, version) == (b"SpA1", 31), path
        return (width, height, data[SPRITE_HEAD.size:SPRITE_HEAD.size + width * height * 4]), frame_w, max(frames, 1)


class UniqueIcons(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.plan = mui.plan()
        entries = json.loads(mui.UNIQUES_JSON.read_text(encoding="utf-8-sig"))
        cls.uniques = {k: v for e in entries for k, v in e.items()}

    def test_every_png_has_a_unique(self):
        self.assertEqual(len(self.plan), len(list(mui.ART.glob("*.png"))))
        self.assertEqual(len(self.plan), 53)

    def test_uniques_point_at_their_icon(self):
        for item in self.plan:
            with self.subTest(item["key"]):
                tiers = self.uniques[item["key"]]
                self.assertEqual(set(tiers.values()), {item["asset"]})
                self.assertTrue(item["asset"].endswith(f"/pd2rx_{item['key']}"))

    def test_sprites_fill_the_footprint(self):
        for item in self.plan:
            with self.subTest(item["key"]):
                width, height = item["size"]
                self.assertEqual(sprite_size(item["sprite"]), (width, height))
                lowend = item["sprite"].with_name(item["sprite"].name.replace(".sprite", ".lowend.sprite"))
                self.assertEqual(sprite_size(lowend), (width // 2, height // 2))

    def test_compendium_cards_show_the_icon(self):
        self.assertEqual([i["key"] for i in self.plan if not i["cards"]], ["embersworn"])  # inactive: no card
        frames = mui.card_frames(Sprites)
        for item in self.plan:
            drawn = mui.cards(mui.fit(Image.open(item["png"]), *item["size"]), frames, item["small"])
            for card_id in item["cards"]:
                for suffix, card in drawn.items():
                    path = mui.card_path(suffix, card_id)
                    with self.subTest(item["key"], card=path.name):
                        (width, height, rgba), _, _ = Sprites.read_sprite(path)
                        self.assertEqual((width, height), (204, 193) if "lowend" in suffix else (408, 386))
                        self.assertTrue(rgba == card.tobytes(), f"{path.name} is not the redrawn card; rerun the tool")

    def test_lowend_cards_keep_the_lowend_frame(self):
        frames = mui.card_frames(Sprites)
        card_id = next(i["cards"][0] for i in self.plan if i["key"] == "achilles_strike")
        for prefix in ("owned", "missing"):
            with self.subTest(prefix):
                (w, h, rgba), _, _ = Sprites.read_sprite(mui.card_path(prefix + ".lowend", card_id))
                card, frame = Image.frombytes("RGBA", (w, h), rgba), frames[prefix + ".lowend"]
                for box in ((0, 0, w, mui.CARD_TOP // 2), (0, (mui.CARD_TOP + mui.CARD_BOX) // 2, w, h)):
                    self.assertEqual(card.crop(box).tobytes(), frame.crop(box).tobytes(), box)

    def test_maps_keep_their_tier_icons(self):
        self.assertFalse(any(k.endswith("_map") for k in (i["key"] for i in self.plan)))
        self.assertEqual(self.uniques["imperial_palace_map"]["normal"], "pd2/cartoicon_red_56")

    def test_fit_scales_and_centres_an_odd_size(self):
        out = mui.fit(Image.new("RGBA", (94, 255), (255, 0, 0, 255)), 98, 294)
        self.assertEqual(out.size, (98, 294))
        box = out.getbbox()
        self.assertEqual((box[0], box[2]), (0, 98))  # width is the limit: 94 -> 98
        self.assertLessEqual(abs(box[1] - (294 - box[3])), 1)  # centred vertically


if __name__ == "__main__":
    unittest.main()
