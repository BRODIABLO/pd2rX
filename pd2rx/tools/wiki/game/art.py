"""Side frames cut from the stone background the mod ships, keeping its corners and borders."""

import functools
import struct

BACKGROUND = "files/data/hd/global/ui/panel/pd2rx/lightning/settings/padbackground.sprite"
HEADER = 40
EDGE = 60


def read(data):
    """(width, height, RGBA) of a one-frame sprite."""
    if data[:4] != b"SpA1" or struct.unpack_from("<H", data, 4)[0] != 31:
        raise SystemExit(f"{BACKGROUND}: not an uncompressed sprite (LFS pointer?)")
    width, height = struct.unpack_from("<II", data, 8)
    return width, height, data[HEADER:HEADER + width * height * 4]


def sprite(width, height, pixels):
    return b"SpA1" + struct.pack("<HHIIIIIIII", 31, width, width, height, 0, 1, 0, 0, len(pixels), 4) + pixels


def cut(background, width, height):
    """The left and top of the background, closed by its own right and bottom edges."""
    full_width, full_height, pixels = background
    stride = full_width * 4
    rows = [pixels[y * stride:y * stride + (width - EDGE) * 4] + pixels[(y + 1) * stride - EDGE * 4:(y + 1) * stride]
            for y in range(full_height)]
    return width, height, b"".join(rows[:height - EDGE] + rows[-EDGE:])


@functools.lru_cache(maxsize=32)  # every build cuts the same few frames
def half(image):
    """Half size for the low-end art: each pixel is the mean of four."""
    width, height, pixels = image
    stride = width * 4
    out = bytearray()
    for y in range(0, height - 1, 2):
        top, bottom = pixels[y * stride:(y + 1) * stride], pixels[(y + 1) * stride:(y + 2) * stride]
        row = bytearray(width // 2 * 4)
        for c in range(4):
            row[c::4] = bytes((a + b + d + e + 2) // 4 for a, b, d, e in
                              zip(top[c::8], top[c + 4::8], bottom[c::8], bottom[c + 4::8]))
        out += row
    return width // 2, height // 2, bytes(out)


def frames(root, sizes):
    """{file name: bytes} of each named (width, height) frame, full and low-end."""
    background = read((root / BACKGROUND).read_bytes())
    out = {}
    for name, (width, height) in sizes.items():
        image = cut(background, width, height)
        out[f"{name}.sprite"] = sprite(*image)
        out[f"{name}.lowend.sprite"] = sprite(*half(image))
    return out
