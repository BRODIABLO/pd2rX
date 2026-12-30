"""The Chronicle panel is in the Dark Cathedral colours, not the old gold (BRODIABLO/Diablo#2050)."""
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / "files/data/hd/global/ui/panel/chronicle"


def pixels(path):
    data = path.read_bytes()
    width, height = struct.unpack_from("<II", data, 8)
    body = data[40:40 + width * height * 4]
    return width, height, struct.unpack_from("<I", data, 20)[0], zip(*(body[i::4] for i in range(4)))


class ChronicleCathedral(unittest.TestCase):
    def test_no_gold_is_left(self):
        sprites = sorted(ART.glob("*.sprite"))
        self.assertEqual(len(sprites), 46)
        for path in sprites:
            with self.subTest(path.name):
                gold = sum(1 for r, g, b, a in pixels(path)[3] if a > 40 and r > 60 and r > g * 1.12 and g > b * 1.25)
                self.assertEqual(gold, 0)

    def test_lit_frames_and_dividers_are_crimson(self):
        for name in ("chronicle_tabs", "slot_list_small", "slot_list_medium", "slot_list_small_golddeco", "slot_reward",
                     "btn_view_rewards", "slot_list_item_divider", "slot_list_item_divider_xl"):
            for suffix in (".sprite", ".lowend.sprite"):
                with self.subTest(name + suffix):
                    self.assertTrue(any(r > 60 and g < r * 0.4 for r, g, _, _ in pixels(ART / (name + suffix))[3]))

    def test_each_sprite_keeps_its_frames_and_lowend_twin(self):
        frames = {"btn_collapse": 8, "btn_view_rewards": 4, "chronicle_tabs": 2, "slot_reward": 3}
        for path in ART.glob("*.sprite"):
            if ".lowend" in path.name:
                continue
            with self.subTest(path.name):
                width, height, count, _ = pixels(path)
                low = pixels(path.with_name(path.name.replace(".sprite", ".lowend.sprite")))
                self.assertEqual(count, low[2])
                self.assertEqual(count, frames.get(path.stem, count))
                self.assertLessEqual(abs(width - 2 * low[0]), 2 * count)
                self.assertLessEqual(abs(height - 2 * low[1]), 2)


if __name__ == "__main__":
    unittest.main()
