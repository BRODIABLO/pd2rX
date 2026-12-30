"""tools/address_rows.py: which signatures get a row, on a made-up image. The real dump is not in the repository."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import address_rows  # noqa: E402

SECTIONS = [{"name": ".text", "rva": 0x100, "vsize": 0x100, "chars": 0x60000020},
            {"name": ".pdata", "rva": 0x300, "vsize": 24, "chars": 0x40000040}]


def image():
    data = bytearray(0x400)
    data[0x110:0x114] = b"\x11\x22\x33\x44"
    data[0x120:0x127] = b"\x51\x52" + struct.pack("<i", 0x200 - 0x126) + b"\x53"
    data[0x130:0x137] = b"\x54\x52" + struct.pack("<i", 0x9000) + b"\x53"
    data[0x140:0x146] = b"\x61\x61\x61\x00\x71\x72"
    data[0x210:0x212] = b"\x71\x72"  # outside the executable section
    struct.pack_into("<III", data, 0x300, 0x10c, 0x118, 0)
    return bytes(data)


class AddressRows(unittest.TestCase):
    def rows(self, *found):
        return address_rows.rows(found, image(), SECTIONS)

    def test_kept(self):
        kept, left = self.rows(("Code", "Code", 2, 0, "11 ?? 33 44"), ("Rip", "Rip", 2, 6, "51 52 ?? ?? ?? ?? 53"),
                               ("Start", "Code", -4, 0, "11 22"), ("Once", "Code", 0, 0, "71 72"), ("CacheOnly", "Code", 0, 0, ""))
        self.assertEqual(kept, [("Code", 0x110), ("Rip", 0x120), ("Start", 0x110), ("Once", 0x144)])
        self.assertEqual(left, [])

    def test_left_to_the_search(self):
        kept, left = self.rows(("Gone", "Code", 0, 0, "99 98"), ("Twice", "Code", 0, 0, "61 61"), ("Moved", "Rip", 2, 6, "54 52 ?? ?? ?? ?? 53"),
                               ("NoStart", "Code", -3, 0, "11 22"))
        self.assertEqual(kept, [])
        self.assertEqual(left, ["Gone not found", "Twice found more than once", "Moved outside", "NoStart outside"])

    def test_reads_both_signature_files(self):
        text = 'D2R_SIG(A, item, Code, -1, 0, "48 ??")\nPD2R_SIG(B, Rip, 3, 7, "4c")  // 0x10: note\n// D2R_SIG(name, area, kind, at, next, pattern)\n'
        self.assertEqual(address_rows.entries(text), [("A", "Code", -1, 0, "48 ??"), ("B", "Rip", 3, 7, "4c")])


if __name__ == "__main__":
    unittest.main()
