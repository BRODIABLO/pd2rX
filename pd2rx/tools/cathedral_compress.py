"""Compress raw Moonlit Cathedral strips (SpA1 v31, RGBA) to BC3 (SpA1 v61), which D2R reads directly.

Needs numpy and quicktex, for example: uv run --with numpy --with quicktex python pd2rx/tools/cathedral_compress.py IN OUT
"""
import argparse
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import struct

HEADER = struct.Struct("<4sHH8I")
LEVEL = 12  # quicktex quality, 0 to 18


def compress(data):
    import numpy as np
    from quicktex import RawTexture
    from quicktex.s3tc.bc3 import BC3Encoder

    magic, version, width, total, height, z, frames, a, b, size, channels = HEADER.unpack_from(data)
    if (magic, version, channels) != (b"SpA1", 31, 4) or size != total * height * 4 or len(data) != HEADER.size + size:
        raise ValueError("Expected an uncompressed SpA1 v31 strip")
    if total % 4:
        raise ValueError("The strip's total width must be a multiple of 4")
    image = np.frombuffer(data, "u1", offset=HEADER.size).reshape(height, total, 4)
    pad = -height % 4
    if pad:  # BC3 needs whole 4-pixel blocks: repeat the last row's colour, fully transparent
        image = np.concatenate([image, np.repeat(image[-1:], pad, 0) * np.array([1, 1, 1, 0], "u1")])
    blocks = BC3Encoder(LEVEL).encode(RawTexture.frombytes(image.tobytes(), total, height + pad)).tobytes()
    return HEADER.pack(magic, 61, width, total, height + pad, z, frames, a, b, len(blocks), channels) + blocks


def convert(paths):
    source, target = paths
    target.write_bytes(compress(source.read_bytes()))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Directory of raw flame* and storm* strips")
    parser.add_argument("output", type=Path, help="New directory for the compressed strips")
    args = parser.parse_args()
    names = sorted(p for kind in ("flame", "storm") for p in args.source.glob(kind + "*.sprite"))
    if not names:
        parser.error("No flame or storm strips found")
    args.output.mkdir(parents=True)
    with ProcessPoolExecutor(8) as pool:
        list(pool.map(convert, [(p, args.output / p.name) for p in names]))


if __name__ == "__main__":
    main()
