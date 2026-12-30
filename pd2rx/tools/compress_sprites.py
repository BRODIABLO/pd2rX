"""Compress raw sprites (SpA1 v31, RGBA) to BC3 (SpA1 v61), which D2R reads directly.

Used for the Moonlit Cathedral's flame and storm strips and the Compendium's cards.
Needs numpy and quicktex, for example:
    uv run --with numpy --with quicktex python pd2rx/tools/compress_sprites.py cathedral IN OUT
"""
import argparse
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import struct

HEADER = struct.Struct("<4sHH8I")
LEVEL = 12  # quicktex quality, 0 to 18
KINDS = {"cathedral": ("flame*.sprite", "storm*.sprite"), "compendium": ("owned*_*.sprite", "missing*_*.sprite")}
# A 408x386 card and its 204x193 twin are padded to heights that keep the twin at exactly half size.
CARD_HEIGHTS = {386: 392, 193: 196}


def compress(data, padded_height=None):
    """BC3 bytes for one raw sprite. Rows added below the picture, up to padded_height, are fully transparent."""
    import numpy as np
    from quicktex import RawTexture
    from quicktex.s3tc.bc3 import BC3Encoder

    magic, version, width, total, height, z, frames, a, b, size, channels = HEADER.unpack_from(data)
    if (magic, version, channels) != (b"SpA1", 31, 4) or size != total * height * 4 or len(data) != HEADER.size + size:
        raise ValueError("Expected an uncompressed SpA1 v31 sprite")
    if total % 4:
        raise ValueError("The sprite's total width must be a multiple of 4")
    image = np.frombuffer(data, "u1", offset=HEADER.size).reshape(height, total, 4)
    padded_height = padded_height or height + -height % 4
    if padded_height < height or padded_height % 4:
        raise ValueError("The padded height must be a multiple of 4 and hold the picture")
    pad = padded_height - height
    if pad:  # BC3 needs whole 4-pixel blocks: repeat the last row's colour, fully transparent
        image = np.concatenate([image, np.repeat(image[-1:], pad, 0) * np.array([1, 1, 1, 0], "u1")])
    blocks = BC3Encoder(LEVEL).encode(RawTexture.frombytes(image.tobytes(), total, height + pad)).tobytes()
    return HEADER.pack(magic, 61, width, total, height + pad, z, frames, a, b, len(blocks), channels) + blocks


def compress_card(data):
    return compress(data, CARD_HEIGHTS[HEADER.unpack_from(data)[4]])


def convert(job):
    kind, source, target = job
    target.write_bytes((compress_card if kind == "compendium" else compress)(source.read_bytes()))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kind", choices=sorted(KINDS))
    parser.add_argument("source", type=Path, help="Directory of raw sprites")
    parser.add_argument("output", type=Path, help="New directory for the compressed sprites")
    args = parser.parse_args()
    names = sorted(p for pattern in KINDS[args.kind] for p in args.source.glob(pattern))
    if not names:
        parser.error("No sprites of that kind found")
    args.output.mkdir(parents=True)
    with ProcessPoolExecutor(8) as pool:
        list(pool.map(convert, [(args.kind, p, args.output / p.name) for p in names], chunksize=16))


if __name__ == "__main__":
    main()
