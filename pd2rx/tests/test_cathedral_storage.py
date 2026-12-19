"""Exact storage checks for the offline Cathedral strip codec."""
import struct
import unittest

from pd2rx.tools.cathedral_storage import decode, encode


def sprite(width, stride, height, pixels):
    return struct.pack("<4sHH8I", b"SpA1", 31, width, stride * 3, height, 0, 3, 0, 0, len(pixels), 4) + pixels


class CathedralStorage(unittest.TestCase):
    def test_round_trip_with_guards_and_transparent_color(self):
        visible = bytes([255, 17, 3, 0, 0, 12, 251, 1])
        row = b"".join(visible + bytes([n, 8, 31, 99, 71, 92, 5, 255 - n]) for n in range(3))
        hd = sprite(2, 4, 2, row * 2)
        low = sprite(1, 1, 1, bytes([128, 15, 127, 1] * 3))
        stored = encode(hd, low)
        self.assertEqual(stored, encode(hd, low))
        self.assertEqual(decode(stored), (hd, low))
        with self.assertRaises(ValueError):
            encode(hd, low[:-1] + b"x")
        with self.assertRaises(ValueError):
            decode(stored[:-1])

    def test_temporal_wrap_and_unpadded_stride(self):
        values = [255, 1, 254]
        hd = sprite(2, 2, 2, b"".join(bytes([v]) * 8 for v in values) * 2)
        low = sprite(1, 1, 1, b"".join(bytes([v]) * 4 for v in values))
        self.assertEqual(decode(encode(hd, low)), (hd, low))
        with self.assertRaises(ValueError):
            encode(hd + b"extra", low)
        with self.assertRaises(ValueError):
            decode(hd)

    def test_half_resolution_strip_with_copied_twin(self):
        visible = bytes([255, 17, 3, 0, 0, 12, 251, 1, 9, 9, 9, 9])
        row = b"".join(visible + bytes([n, 8, 31, 255 - n]) for n in range(3))
        hd = sprite(3, 4, 2, row * 2)
        stored = encode(hd, hd)
        self.assertTrue(stored.startswith(b"MC17"))
        self.assertEqual(decode(stored), (hd, hd))
        with self.assertRaises(ValueError):
            encode(hd, hd[:-1] + b"x")
