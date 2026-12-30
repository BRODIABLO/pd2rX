"""Ship and check painted UI panels as BC3 sprites (SpA1 v61), a quarter of the raw v31 size.

BC3 stores whole 4-pixel blocks, so the strip gets transparent guard pixels on the right and bottom; the frame width
in the header stays the painted one. Compressing needs quicktex (see cathedral_compress.py); checking does not.
"""
import hashlib
import json
from pathlib import Path

import numpy as np
from PIL import Image

from cathedral_compress import HEADER, compress

MEAN_ERROR = 3.0  # of 255; the shipped panels measure 1.8 to 2.3


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def pad_width(raw):
    magic, version, width, total, height, z, frames, a, b, _, channels = HEADER.unpack_from(raw)
    if frames != 1 or total != width:
        raise ValueError("Expected a single-frame panel")
    image = np.frombuffer(raw, "u1", offset=HEADER.size).reshape(height, width, 4)
    pad = -width % 4
    guard = np.repeat(image[:, -1:], pad, 1) * np.array([1, 1, 1, 0], "u1")
    body = np.concatenate([image, guard], 1).tobytes()
    return HEADER.pack(magic, version, width, width + pad, height, z, frames, a, b, len(body), channels) + body


def read(path, height):
    """The painted part of a shipped v61 panel as an RGBA array."""
    data = Path(path).read_bytes()
    magic, version, width, total, stored, _, frames, _, _, size, _ = HEADER.unpack_from(data)
    if (magic, version, frames, size) != (b"SpA1", 61, 1, total * stored) or len(data) != HEADER.size + size:
        raise ValueError(f"{path}: expected a single-frame BC3 sprite")
    if (total, stored) != ((width + 3) // 4 * 4, (height + 3) // 4 * 4):
        raise ValueError(f"{path}: unexpected strip size {total} x {stored}")
    return np.asarray(Image.frombytes("RGBA", (total, stored), data[HEADER.size:], "bcn", 3))[:height, :width]


def check(raw_root, root, manifest):
    """Compare each shipped panel with the raw build in raw_root, and with the digests in the manifest."""
    expected = json.loads(manifest.read_text("utf-8"))["outputs"]
    for output in expected:
        shipped, raw = root / output["file"], (raw_root / output["file"]).read_bytes()
        if digest(shipped) != output["sha256"]:
            raise ValueError(f"{output['file']} differs from {manifest.name}")
        width, height = HEADER.unpack_from(raw)[3:5]
        painted = np.frombuffer(raw, "u1", offset=HEADER.size).reshape(height, width, 4).astype(int)
        actual = read(shipped, height)
        if actual.shape != painted.shape or actual[:, :, 3].min() != 255:
            raise ValueError(f"{output['file']}: wrong size or transparent pixels")
        error = np.abs(actual[:, :, :3] - painted[:, :, :3]).mean()
        if error > MEAN_ERROR:
            raise ValueError(f"{output['file']}: mean error {error:.2f}, not the registered painting")


def ship(raw_root, root, manifest, result):
    """Compress the raw build into root and record the shipped files in the manifest."""
    for output in result["outputs"]:
        target = root / output["file"]
        target.write_bytes(compress(pad_width((raw_root / output["file"]).read_bytes())))
        output.update(bytes=target.stat().st_size, sha256=digest(target))
        print(f"Wrote {output['file']} ({output['bytes']:,} bytes)")
    manifest.write_text(json.dumps(result, indent=2) + "\n", "utf-8", newline="\n")
    check(raw_root, root, manifest)
