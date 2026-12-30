"""Skill icons cut from a sprite sheet pd2rX ships, written as PNG with the standard library only."""

import struct
import zlib


def png(width, rows):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, len(rows), 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(b"\0" + row for row in rows), 9)) + chunk(b"IEND", b""))


def cut(sheet, frames, frame):
    """PNG bytes of one frame of an uncompressed SpA1 sheet: width and height at byte 8, RGBA from byte 40."""
    width, height = struct.unpack("<II", sheet[8:16])
    if sheet[:4] != b"SpA1" or len(sheet) < 40 + width * height * 4 or not 0 <= frame < frames:
        raise ValueError(f"icon sheet: no uncompressed frame {frame} of {frames}")
    wide = width // frames
    starts = (40 + (y * width + frame * wide) * 4 for y in range(height))
    return png(wide, [sheet[start:start + wide * 4] for start in starts])
