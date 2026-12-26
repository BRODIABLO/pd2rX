"""RGB frames -> a D2R animated strip (.sprite, SpA1 version 61, BC3) with its half-size .lowend.sprite twin."""
from __future__ import annotations

import io
import os
import struct
from pathlib import Path

FPS = 12
SIZE = (400, 224)
MAX_STRIP = 16384  # the widest strip the game draws, in pixels


HEADER = struct.Struct("<4sHHIIIIIIII")


def _encode(strip, frame_width: int, frames: int) -> bytes:
    buffer = io.BytesIO()
    strip.save(buffer, "DDS", pixel_format="DXT5")
    data = buffer.getvalue()[128:]  # the DDS header; BC3 is 1 byte per pixel
    if len(data) != strip.width * strip.height:
        raise ValueError(f"BC3 gave {len(data)} bytes for a {strip.size} strip")
    return HEADER.pack(b"SpA1", 61, frame_width, strip.width, strip.height, 0, frames, 0, 0, len(data), 4) + data


def check(clip: bytes, twin: bytes) -> None:
    """Refuse a pair the window would draw wrong: not 400x224 a frame, or a twin that is not its half-size copy."""
    counts = []
    for label, data, shrink in (("clip", clip, 1), ("lowend twin", twin, 2)):
        _, _, frame_width, width, height, _, frames = HEADER.unpack_from(data)[:7]
        size = (SIZE[0] // shrink, SIZE[1] // shrink)
        if (frame_width, height) != size or width != size[0] * frames or not frames:
            raise ValueError(f"the {label} is {frames} frames of {frame_width}x{height}, not of {size[0]}x{size[1]}")
        counts.append(frames)
    if counts[0] != counts[1]:
        raise ValueError(f"the clip has {counts[0]} frames and its lowend twin {counts[1]}")


def write(path: Path, frames: list) -> int:
    """Write `frames` (400x224 PIL images) to `path` and its .lowend twin, once both pass `check`; the bytes of both."""
    from PIL import Image

    path = Path(path)
    count = len(frames)
    if any(frame.size != SIZE for frame in frames) or not 0 < SIZE[0] * count <= MAX_STRIP:
        raise ValueError(f"a clip is 1 to {MAX_STRIP // SIZE[0]} frames of {SIZE[0]}x{SIZE[1]}")
    encoded = []
    for shrink in (1, 2):
        size = (SIZE[0] // shrink, SIZE[1] // shrink)
        strip = Image.new("RGBA", (size[0] * count, size[1]))
        for index, frame in enumerate(frames):
            strip.paste(frame.convert("RGBA").resize(size, Image.LANCZOS), (index * size[0], 0))
        encoded.append(_encode(strip, size[0], count))
    check(*encoded)
    path.parent.mkdir(parents=True, exist_ok=True)
    targets = (path, path.with_name(path.stem + ".lowend.sprite"))
    replace_both(targets, encoded)
    return sum(map(len, encoded))


def replace_both(targets: tuple, encoded: list[bytes]) -> None:
    """Write every file beside its target first, so a failed write leaves the old pair as it was."""
    temporaries = [target.with_name(target.name + ".tmp") for target in targets]
    try:
        for temporary, data in zip(temporaries, encoded):
            temporary.write_bytes(data)
        for temporary, target in zip(temporaries, targets):
            os.replace(temporary, target)
    finally:
        for temporary in temporaries:
            temporary.unlink(missing_ok=True)
