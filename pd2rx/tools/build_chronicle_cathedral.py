"""Recolour the Chronicle panel's art from aged gold to the Dark Cathedral look.

Gold frames, arrows, tracks and bars become pale iron; the cracks of selected and hovered frames and the line under a
found item's name become crimson. Shapes, sizes, frame counts and alpha do not change. It reads the gold art from the
commit that still had it, so it can run again. Needs numpy: python pd2rx/tools/build_chronicle_cathedral.py
"""
import struct
import subprocess
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
FOLDER = "files/data/hd/global/ui/panel/chronicle"
SOURCE = "04837082fe1601b0470fae62251c2ad30aa03e6c"  # the last pd2rX commit with the gold Chronicle art
HEADER = 40
# Sprites whose later frames are lit: the brightness (0-1) where a warm pixel starts to be a crack, and where it is one.
LIT = {
    "chronicle_tabs": (0.16, 0.34),
    "slot_list_small": (0.16, 0.34),
    "slot_list_medium": (0.16, 0.34),
    "slot_list_small_golddeco": (0.16, 0.34),
    "slot_reward": (0.30, 0.50),
}
STONE_LIT = {"btn_view_rewards": (0.08, 0.20)}  # the same, above the frame's own stone: hover lights the whole face
DIVIDERS = {"slot_list_item_divider": 0.158, "slot_list_item_divider_xl": 0.149}  # where the line starts, in widths
BORDER = 0.2  # a pixel this bright in the unlit frame is border, not crack


def ramp(value, low, high):
    return np.clip((value - low) / (high - low), 0, 1)


def grow(mask):
    """mask, one pixel wider on every side."""
    pad = np.pad(mask, 1)
    return np.logical_or.reduce([pad[1 + y:pad.shape[0] - 1 + y, 1 + x:pad.shape[1] - 1 + x]
                                 for y in (-1, 0, 1) for x in (-1, 0, 1)])


def crimson_weight(name, value, saturation, frames):
    """How much of each pixel turns crimson; the rest turns iron."""
    height, width = value.shape
    weight = np.zeros_like(value)
    if name in LIT or name in STONE_LIT:
        step = width // frames
        border = grow(value[:, :step] > BORDER)
        if name in STONE_LIT:  # its carved frame is too dark in the unlit state to find by brightness
            edge = height // 11
            border = np.ones_like(border)
            border[edge:-edge, edge:-edge] = False
        for frame in range(1, frames):
            cell = np.s_[:, frame * step:(frame + 1) * step]
            low, high = LIT.get(name) or np.median(value[cell]) + STONE_LIT[name]
            weight[cell] = ramp(value[cell], low, high) * ramp(saturation[cell], 0.2, 0.45) * ~border
    elif name in DIVIDERS:
        line = np.s_[int(height * 0.29):int(height * 0.42), int(width * DIVIDERS[name]):int(width * 0.99)]
        weight[line] = ramp(value[line], 0.18, 0.3)
    return weight


def recolour(name, pixels, frames):
    """pixels (height, width, RGBA) in the Cathedral colours, alpha unchanged."""
    colour = pixels[..., :3].astype(float) / 255
    value = colour.max(-1)
    saturation = (value - colour.min(-1)) / np.maximum(value, 1 / 255)
    luma = colour @ np.array([0.3, 0.55, 0.15])
    if name == "btn_collapse":
        luma = luma ** 1.35  # its whole face is lit metal; keep it as dark as the other Cathedral buttons
    iron = luma[..., None] * np.array([0.98, 1.0, 1.01])
    core = ramp(value, 0.75, 1.0)
    crimson = value[..., None] * np.stack([np.full_like(value, 0.95), 0.05 + 0.40 * core, 0.09 + 0.38 * core], -1)
    weight = crimson_weight(name, value, saturation, frames)[..., None]
    out = pixels.copy()
    out[..., :3] = np.clip((iron * (1 - weight) + crimson * weight) * 255 + 0.5, 0, 255).astype(np.uint8)
    return out


def convert(name, data):
    """The .sprite file data, recoloured. name is the sprite's, without .lowend or .sprite."""
    width, height = struct.unpack_from("<II", data, 8)
    frames = struct.unpack_from("<I", data, 20)[0]
    end = HEADER + width * height * 4
    pixels = np.frombuffer(data[HEADER:end], np.uint8).reshape(height, width, 4)
    return data[:HEADER] + recolour(name, pixels, frames).tobytes() + data[end:]


def git(*args):
    return subprocess.run(["git", "-C", str(ROOT), *args], capture_output=True, check=True).stdout


def main():
    paths = git("ls-tree", "-r", "--name-only", SOURCE, FOLDER).decode().split()
    for path in paths:
        (ROOT / path).write_bytes(convert(Path(path).name.split(".")[0], git("show", f"{SOURCE}:{path}")))
    print(f"wrote {len(paths)} sprites")


if __name__ == "__main__":
    main()
