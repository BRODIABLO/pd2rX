"""RGB frames -> a D2R animated strip (.sprite, SpA1 version 61, BC3) with its half-size .lowend.sprite twin."""
from __future__ import annotations

import io
import struct
from pathlib import Path

FPS = 12
SIZE = (400, 224)
MAX_STRIP = 16384  # the widest strip the game draws, in pixels


def _write(path: Path, strip, frame_width: int, frames: int) -> None:
    buffer = io.BytesIO()
    strip.save(buffer, "DDS", pixel_format="DXT5")
    data = buffer.getvalue()[128:]  # the DDS header; BC3 is 1 byte per pixel
    if len(data) != strip.width * strip.height:
        raise ValueError(f"BC3 gave {len(data)} bytes for a {strip.size} strip")
    header = struct.pack("<4sHHIIIIIIII", b"SpA1", 61, frame_width, strip.width, strip.height, 0, frames, 0, 0,
                         len(data), 4)
    path.write_bytes(header + data)


def write(path: Path, frames: list) -> int:
    """Write `frames` (PIL images of one size) to `path` and its .lowend twin; the bytes of both."""
    from PIL import Image

    path = Path(path)
    width, height = frames[0].size
    count = len(frames)
    if width * count > MAX_STRIP or width % 8 or height % 8:
        raise ValueError(f"{count} frames of {width}x{height} do not fit a strip")
    path.parent.mkdir(parents=True, exist_ok=True)
    twin = path.with_name(path.stem + ".lowend.sprite")
    for target, shrink in ((path, 1), (twin, 2)):
        size = (width // shrink, height // shrink)
        strip = Image.new("RGBA", (size[0] * count, size[1]))
        for index, frame in enumerate(frames):
            strip.paste(frame.convert("RGBA").resize(size, Image.LANCZOS), (index * size[0], 0))
        _write(target, strip, size[0], count)
    return path.stat().st_size + twin.stat().st_size
