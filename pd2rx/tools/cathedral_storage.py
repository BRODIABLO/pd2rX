"""Reversible offline storage for paired Cathedral SpA1 strips. Never stage encoded data."""
import argparse
import hashlib
import json
from pathlib import Path
import struct


HEADER = struct.Struct("<4sHH8I")
ROOT = Path(__file__).resolve().parents[2]
MAGIC = b"MC16"  # full-resolution strip; its low-end twin is the 2x2 half of the visible width
COPY = b"MC17"  # half-resolution strip (BRODIABLO/Diablo#1298); its low-end twin is a byte copy


def pixels(data):
    import numpy as np

    if len(data) < HEADER.size:
        raise ValueError("Truncated sprite")
    magic, version, width, total, height, z, frames, a, b, size, channels = HEADER.unpack_from(data)
    if (magic, version, z, a, b, channels) != (b"SpA1", 31, 0, 0, 0, 4):
        raise ValueError("Expected uncompressed SpA1 v31")
    if (not frames or not width or not height
            or total not in (frames * width, frames * (width + 1), frames * (width + 2)) or total > 16384
            or size != total * height * 4 or len(data) != HEADER.size + size):
        raise ValueError("Invalid HD strip dimensions or payload")
    return np.frombuffer(data, "u1", offset=HEADER.size).reshape(height, frames, -1, 4), width


def lowend(image, width):
    # Match export.py's half() after excluding the two rolled guard columns.
    if width % 2 or image.shape[0] % 2:
        raise ValueError("Odd full-resolution strip")
    visible = image[:, :, :width]
    half = (visible[::2, :, ::2].astype("uint16") + visible[1::2, :, ::2]
            + visible[::2, :, 1::2] + visible[1::2, :, 1::2] + 2) // 4
    height, frames, stride, _ = half.shape
    return HEADER.pack(b"SpA1", 31, stride, stride * frames, height, 0, frames, 0, 0, half.size, 4) + half.astype("u1").tobytes()


def encode(hd, low):
    image, width = pixels(hd)
    if low == hd:
        magic = COPY
    elif lowend(image, width) == low:
        magic = MAGIC
    else:
        raise ValueError("Low-end sprite cannot be reconstructed exactly")
    delta = image.copy()
    delta[:, 1:] -= image[:, :-1]
    return magic + hd[:HEADER.size] + delta.transpose(3, 0, 2, 1).tobytes()


def decode(data):
    import numpy as np

    magic = bytes(data[:len(MAGIC)])
    if magic not in (MAGIC, COPY):
        raise ValueError("Expected MC16 or MC17")
    body = memoryview(data)[len(MAGIC):]
    raw, width = pixels(body)
    height, frames, stride, _ = raw.shape
    delta = raw.reshape(4, height, stride, frames).transpose(1, 3, 2, 0)
    image = np.cumsum(delta, axis=1, dtype="uint8")
    hd = bytes(body[:HEADER.size]) + image.tobytes()
    return hd, hd if magic == COPY else lowend(image, width)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=["encode", "decode"])
    parser.add_argument("source", type=Path, help="Flat mc12d6 directory or offline backup")
    parser.add_argument("output", type=Path, help="New directory outside the release")
    args = parser.parse_args()
    index = json.loads((ROOT / "pd2rx/art/moonlit-cathedral/index.json").read_bytes())["files"]
    entries = {Path(k).name: v for k, v in index.items() if "/mc12d6/" in k and k.endswith(".sprite")}
    names = sorted(n for n in entries if not n.endswith(".lowend.sprite"))
    if len(names) != 294 or len(entries) != 588:
        parser.error("Unexpected Cathedral playback inventory")
    args.output.mkdir(parents=True)
    for name in names:
        twin = name.replace(".sprite", ".lowend.sprite")
        packed = name + ".mc16"
        if args.mode == "encode":
            pair = tuple((args.source / n).read_bytes() for n in (name, twin))
            blob = encode(*pair)
            if decode(blob) != pair:
                raise ValueError(f"Round trip failed for {name}")
            outputs = [(packed, blob)]
        else:
            pair = decode((args.source / packed).read_bytes())
            outputs = zip((name, twin), pair)
        for n, data in zip((name, twin), pair):
            if hashlib.sha256(data).hexdigest() != entries[n]:
                raise ValueError(f"Unapproved bytes for {n}")
        for n, data in outputs:
            with (args.output / n).open("xb") as stream:
                stream.write(data)


if __name__ == "__main__":
    main()
