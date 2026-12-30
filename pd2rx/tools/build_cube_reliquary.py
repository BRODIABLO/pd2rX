"""Register the approved Cube painting and export the native desktop/controller sprites.

The native inventory and buttons keep their geometry. Only their painted surround is fitted.
The original Cube resources remain inputs to the Sacrifice Altar builder.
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
ART = ROOT / "pd2rx/art/cube-reliquary"
SPEC = ART / "registration.json"
sys.path.insert(0, str(ROOT / "tools"))
import pd2_art  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent))
import panel_bc3  # noqa: E402


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load_source() -> tuple[dict, Image.Image]:
    spec = json.loads(SPEC.read_text("utf-8"))
    source = ART / spec["source"]["file"]
    if digest(source) != spec["source"]["sha256"]:
        raise ValueError("source.png differs from the approved source in registration.json")
    with Image.open(source) as opened:
        image = opened.convert("RGBA")
    if list(image.size) != spec["source"]["size"]:
        raise ValueError("Unexpected source dimensions")
    return spec, image


def registered_master(spec: dict, source: Image.Image, panel: dict) -> Image.Image:
    registration = spec["registration"]
    sx, sy = registration["source_x"], registration["source_y"]
    dx, dy = panel["destination_x"], panel["destination_y"]
    for old, new, source_end, destination_end in (
            (sx, dx, source.width, panel["size"][0]),
            (sy, dy, source.height, panel["size"][1])):
        if len(old) != len(new) or old[0] != 0 or new[0] != 0:
            raise ValueError("Registration anchors must have matching lengths and start at zero")
        if old[-1] != source_end or new[-1] != destination_end:
            raise ValueError("Registration must cover the whole panel")
        if any(a >= b for values in (old, new) for a, b in zip(values, values[1:])):
            raise ValueError("Registration anchors must increase strictly")
    mesh = []
    for iy in range(len(sy) - 1):
        for ix in range(len(sx) - 1):
            rectangle = (dx[ix], dy[iy], dx[ix + 1], dy[iy + 1])
            quad = (sx[ix], sy[iy], sx[ix], sy[iy + 1],
                    sx[ix + 1], sy[iy + 1], sx[ix + 1], sy[iy])
            mesh.append((rectangle, quad))
    master = source.transform(tuple(panel["size"]), Image.Transform.MESH, mesh, Image.Resampling.BICUBIC)
    return fit_socket(master, registration, panel)


def project(value: float, source: list, destination: list) -> float:
    """Project one source coordinate through the main artwork's registration."""
    i = min(max(bisect.bisect_right(source, value) - 1, 0), len(source) - 2)
    fraction = (value - source[i]) / (source[i + 1] - source[i])
    return destination[i] + fraction * (destination[i + 1] - destination[i])


def fit_socket(master: Image.Image, registration: dict, panel: dict) -> Image.Image:
    """Fit just the small button socket; blend the patch edge into the unchanged stone."""
    local = registration["local_socket"]
    sx, sy = registration["source_x"], registration["source_y"]
    dx, dy = panel["destination_x"], panel["destination_y"]
    outer, inner, area = (local[name] for name in ("source_outer", "source_inner", "source_patch"))
    x0, y0 = math.floor(project(area[0], sx, dx)) - 2, math.floor(project(area[1], sy, dy)) - 2
    x1, y1 = math.ceil(project(area[2], sx, dx)) + 2, math.ceil(project(area[3], sy, dy)) + 2
    bx, by, bw, bh = panel["button_rect"]
    ox0, oy0, ox1, oy1 = panel["socket_outer"]
    source_x = [x0, *(project(v, sx, dx) for v in (outer[0], inner[0], inner[2], outer[2])), x1]
    source_y = [y0, *(project(v, sy, dy) for v in (outer[1], inner[1], inner[3], outer[3])), y1]
    target_x = [x0, ox0, bx, bx + bw, ox1, x1]
    target_y = [y0, oy0, by, by + bh, oy1, y1]
    mesh = []
    for iy in range(5):
        for ix in range(5):
            rectangle = (target_x[ix] - x0, target_y[iy] - y0,
                         target_x[ix + 1] - x0, target_y[iy + 1] - y0)
            quad = (source_x[ix], source_y[iy], source_x[ix], source_y[iy + 1],
                    source_x[ix + 1], source_y[iy + 1], source_x[ix + 1], source_y[iy])
            mesh.append((rectangle, quad))
    width, height = x1 - x0, y1 - y0
    patch = master.transform((width, height), Image.Transform.MESH, mesh, Image.Resampling.BICUBIC)
    feather = local["feather"]
    mask = Image.new("L", (width, height))
    mask.putdata([round(255 * min(1, min(x, y, width - 1 - x, height - 1 - y) / feather))
                  for y in range(height) for x in range(width)])
    master.paste(patch, (x0, y0), mask)
    return master


def native_image(image: Image.Image) -> tuple[int, int, bytes]:
    return image.width, image.height, image.tobytes()


def sprite_image(images, path: Path, frame: int = 0) -> Image.Image:
    (width, height, rgba), frame_width, frame_count = images.read_sprite(path)
    if not 0 <= frame < frame_count:
        raise ValueError(f"No frame {frame} in {path.name}")
    strip = Image.frombytes("RGBA", (width, height), rgba)
    return strip.crop((frame * frame_width, 0, (frame + 1) * frame_width, height))


def make_previews(images, name: str, panel: dict, path: Path, destination: Path) -> None:
    """Inspect decoded production sprites; these images are not game screenshots."""
    destination.mkdir(parents=True, exist_ok=True)
    background = sprite_image(images, path)
    background.save(destination / f"Cube-{name}-background.png")
    controls = background.copy()
    button = ROOT / "files/data/hd/global/ui/panel/horadric_cube/transmutebutton.sprite"
    bx, by, _, _ = panel["button_rect"]
    controls.alpha_composite(sprite_image(images, button), (bx, by))
    if name == "desktop":
        close = ROOT / "files/data/hd/global/ui/panel/closebtn_4x.sprite"
        controls.alpha_composite(sprite_image(images, close), (1075, 9))
    controls.save(destination / f"Cube-{name}-native-controls.png")
    for frame, state in ((1, "pressed"), (2, "hover")):
        preview = background.copy()
        preview.alpha_composite(sprite_image(images, button, frame), (bx, by))
        preview.crop((bx - 20, by - 20, bx + 137, by + 136)).save(destination / f"Cube-{name}-{state}.png")


def build(output_root: Path, preview_dir: Path | None = None) -> dict:
    spec, source = load_source()
    images = pd2_art.modkit()[2]
    outputs = []
    for name, panel in spec["panels"].items():
        path = output_root / panel["sprite"]
        path.parent.mkdir(parents=True, exist_ok=True)
        master = registered_master(spec, source, panel)
        images.write_sprite(path, native_image(master))
        for actual in (path, path.with_name(path.stem + ".lowend.sprite")):
            (width, height, rgba), frame_width, frame_count = images.read_sprite(actual)
            if frame_count != 1 or frame_width != width:
                raise ValueError(f"Expected one frame in {actual.name}")
            if set(rgba[3::4]) != {255}:
                raise ValueError(f"Unexpected transparency in {actual.name}")
            outputs.append({"file": actual.relative_to(output_root).as_posix(), "size": [width, height],
                            "bytes": actual.stat().st_size, "sha256": digest(actual)})
        if preview_dir:
            make_previews(images, name, panel, path, preview_dir)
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
