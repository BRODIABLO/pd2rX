"""Fit the approved Sacrifice Altar painting to its native widgets and export both texture sizes.

Desktop and controller use the same background and local coordinates. The game draws the title,
prompt, items, buttons and focus feedback; the painting supplies the quiet empty item recess.
"""
from __future__ import annotations

import argparse
import bisect
import hashlib
import json
import math
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / "pd2rx/art/altar-sacrificial-slab"
SPEC = ART / "registration.json"
OUT = ROOT / "files/data/hd/global/ui/panel/pd2rx/cathedral/altar_bg.sprite"
sys.path.insert(0, str(ROOT / "tools"))
import pd2_art  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent))
import panel_bc3  # noqa: E402


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load_source() -> tuple[dict, Image.Image]:
    spec = json.loads(SPEC.read_text("utf-8"))
    path = ART / spec["source"]["file"]
    if digest(path) != spec["source"]["sha256"]:
        raise ValueError("The retained Altar source differs from registration.json")
    with Image.open(path) as opened:
        source = opened.convert("RGBA")
    if list(source.size) != spec["source"]["size"]:
        raise ValueError("Unexpected Altar source dimensions")
    if source.getchannel("A").getextrema() != (255, 255):
        raise ValueError("The Altar source must be opaque")
    return spec, source


def validate_axis(source: list, destination: list) -> None:
    if len(source) != len(destination) or len(source) < 2:
        raise ValueError("Registration axes need matching anchor counts")
    if any(a >= b for values in (source, destination) for a, b in zip(values, values[1:])):
        raise ValueError("Registration anchors must increase strictly")


def mesh_image(source: Image.Image, size: tuple, sx: list, sy: list, dx: list, dy: list,
               origin: tuple = (0, 0)) -> Image.Image:
    validate_axis(sx, dx)
    validate_axis(sy, dy)
    mesh = []
    for iy in range(len(sy) - 1):
        for ix in range(len(sx) - 1):
            rectangle = (dx[ix] - origin[0], dy[iy] - origin[1],
                         dx[ix + 1] - origin[0], dy[iy + 1] - origin[1])
            quad = (sx[ix], sy[iy], sx[ix], sy[iy + 1],
                    sx[ix + 1], sy[iy + 1], sx[ix + 1], sy[iy])
            mesh.append((rectangle, quad))
    return source.transform(size, Image.Transform.MESH, mesh, Image.Resampling.BICUBIC)


def project(value: float, source: list, destination: list) -> float:
    index = min(max(bisect.bisect_right(source, value) - 1, 0), len(source) - 2)
    fraction = (value - source[index]) / (source[index + 1] - source[index])
    return destination[index] + fraction * (destination[index + 1] - destination[index])


def fit_recess(master: Image.Image, registration: dict, recess: dict) -> None:
    """Register a painted recess locally, leaving the larger circular relief intact."""
    sx, sy = registration["source_x"], registration["source_y"]
    dx, dy = registration["destination_x"], registration["destination_y"]
    outer, inner, area = (recess[name] for name in ("source_outer", "source_inner", "source_patch"))
    x0, y0 = math.floor(project(area[0], sx, dx)) - 2, math.floor(project(area[1], sy, dy)) - 2
    x1, y1 = math.ceil(project(area[2], sx, dx)) + 2, math.ceil(project(area[3], sy, dy)) + 2
    ox0, oy0, ox1, oy1 = recess["destination_outer"]
    ix0, iy0, ix1, iy1 = recess["destination_inner"]
    source_x = [x0, *(project(value, sx, dx) for value in (outer[0], inner[0], inner[2], outer[2])), x1]
    source_y = [y0, *(project(value, sy, dy) for value in (outer[1], inner[1], inner[3], outer[3])), y1]
    target_x, target_y = [x0, ox0, ix0, ix1, ox1, x1], [y0, oy0, iy0, iy1, oy1, y1]
    if not (0 <= x0 < x1 <= master.width and 0 <= y0 < y1 <= master.height):
        raise ValueError(f"Recess patch escapes the panel: {recess['name']}")
    size = x1 - x0, y1 - y0
    patch = mesh_image(master, size, source_x, source_y, target_x, target_y, (x0, y0))
    mask = Image.new("L", size)
    feather = recess["feather"]
    if feather <= 0:
        raise ValueError("Recess feather must be positive")
    mask.putdata([round(255 * min(1, min(x, y, size[0] - 1 - x, size[1] - 1 - y) / feather))
                  for y in range(size[1]) for x in range(size[0])])
    master.paste(patch, (x0, y0), mask)


def registered_master(spec: dict, source: Image.Image) -> Image.Image:
    registration, size = spec["registration"], tuple(spec["panel"]["size"])
    sx, sy = registration["source_x"], registration["source_y"]
    dx, dy = registration["destination_x"], registration["destination_y"]
    if (sx[0], sy[0], dx[0], dy[0]) != (0, 0, 0, 0):
        raise ValueError("Panel registration must start at zero")
    if (sx[-1], sy[-1]) != source.size or (dx[-1], dy[-1]) != size:
        raise ValueError("Panel registration must cover the full source and destination")
    master = mesh_image(source, size, sx, sy, dx, dy)
    for recess in registration["recesses"]:
        fit_recess(master, registration, recess)
    return master


def compose() -> tuple[int, int, bytes]:
    """Return the registered Altar background as a modkit RGBA image."""
    spec, source = load_source()
    master = registered_master(spec, source)
    return master.width, master.height, master.tobytes()


def sprite_image(images, path: Path, frame: int = 0) -> Image.Image:
    (width, height, rgba), frame_width, count = images.read_sprite(path)
    if not 0 <= frame < count:
        raise ValueError(f"Missing frame {frame} in {path.name}")
    strip = Image.frombytes("RGBA", (width, height), rgba)
    return strip.crop((frame * frame_width, 0, (frame + 1) * frame_width, height))


def make_previews(images, path: Path, destination: Path) -> None:
    """Decode the actual export and composite existing controls; these are not game screenshots."""
    destination.mkdir(parents=True, exist_ok=True)
    background = sprite_image(images, path)
    background.save(destination / "Sacrifice-Altar-1162x1507.png")
    button = ROOT / "files/data/hd/global/ui/panel/horadric_cube/transmutebutton.sprite"
    controls = background.copy()
    controls.alpha_composite(sprite_image(images, button), (520, 969))
    controls.save(destination / "Sacrifice-Altar-Controller-Preview.png")
    close = ROOT / "files/data/hd/global/ui/panel/closebtn_4x.sprite"
    controls.alpha_composite(sprite_image(images, close), (1075, 9))
    controls.save(destination / "Sacrifice-Altar-Desktop-Preview.png")
    for frame, state in enumerate(("normal", "pressed", "hover")):
        preview = background.copy()
        preview.alpha_composite(sprite_image(images, button, frame), (520, 969))
        preview.crop((490, 939, 667, 1115)).save(destination / f"Sacrifice-Altar-button-{state}.png")


def build(output_root: Path, preview_dir: Path | None = None) -> dict:
    spec, source = load_source()
    images = pd2_art.modkit()[2]
    master = registered_master(spec, source)
    relative = Path(spec["panel"]["sprite"])
    if relative != OUT.relative_to(ROOT):
        raise ValueError("The Altar keeps its existing shared background resource")
    path = output_root / relative
    images.write_sprite(path, (master.width, master.height, master.tobytes()))
    outputs = []
    for actual, expected_size in ((path, (1162, 1507)),
                                  (path.with_name("altar_bg.lowend.sprite"), (581, 753))):
        (width, height, rgba), frame_width, count = images.read_sprite(actual)
        if (width, height) != expected_size or frame_width != width or count != 1:
            raise ValueError(f"Unexpected frame metadata in {actual.name}")
        if len(rgba) != width * height * 4 or set(rgba[3::4]) != {255}:
            raise ValueError(f"Unexpected pixel payload in {actual.name}")
        outputs.append({"file": actual.relative_to(output_root).as_posix(), "size": [width, height],
                        "bytes": actual.stat().st_size, "sha256": digest(actual)})
    if preview_dir:
        make_previews(images, path, preview_dir)
    return {"source_sha256": spec["source"]["sha256"], "outputs": outputs}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Compare the shipped sprites with a fresh raw build")
    parser.add_argument("--preview-dir", type=Path, help="Write raw build previews outside the game files")
    args = parser.parse_args()
    manifest = ART / "outputs.json"
    with tempfile.TemporaryDirectory() as temporary:
        raw = Path(temporary)
        result = build(raw, args.preview_dir)
        if args.check:
            panel_bc3.check(raw, ROOT, manifest)
            print("PASS: the shipped sprites match the registered painting")
        else:
            panel_bc3.ship(raw, ROOT, manifest, result)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
