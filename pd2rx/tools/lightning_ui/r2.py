"""Native Lightning panel compiler. No engine-specific slicing at runtime."""
from pathlib import Path
from functools import lru_cache
import hashlib
import os

import numpy as np
from PIL import Image

PACK = Path(os.getenv("LIGHTNING_R2", Path(__file__).parent / "pd2rX-UI-Revamp-Corrections"))


def _source(name, expected):
    path = PACK / "donors" / name
    if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise ValueError(f"Wrong R2 donor: {path}")
    return Image.open(path).convert("RGBA")


_trim = _source("frame/fine-trim-source.png", "646d476d0191f9f42539a9029571aa6d3fec1932b537eaaabff27ca2583f9d8a")
_tile = _source("materials/normalized-charcoal-stone.png", "b6a9e4ea8eab100d97303c456114db45bec44d89577be55638fbacdececf9dc9")
BAND = 16
CAP = 46  # keep the corner volute and the adjoining leaf on both axes
JEWEL = 40


def stone(size):
    """Extend one HD field from the panel origin, blending 112px overlapping margins."""
    w, h = size
    tw, th = _tile.size
    if w <= tw and h <= th:
        return _tile.crop((0, 0, w, h))
    out = Image.new("RGBA", size)
    feather = 112
    ramp = Image.linear_gradient("L").resize((1, feather))
    for y in range(0, h, th - feather):
        if y and y + feather >= h:
            break
        strip = Image.new("RGBA", (w, th))
        for x in range(0, w, tw - feather):
            if x and x + feather >= w:
                break
            if x:
                mask = Image.new("L", _tile.size, 255)
                mask.paste(ramp.transpose(Image.Transpose.TRANSPOSE).resize((feather, th)))
                strip.paste(_tile, (x, 0), mask)
            else:
                strip.paste(_tile)
        if y:
            mask = Image.new("L", strip.size, 255)
            mask.paste(ramp.resize((w, feather)))
            out.paste(strip, (0, y), mask)
        else:
            out.paste(strip)
    return out


def _extract(crop):
    # Use the metal's warm chroma and specular highlights for coverage.
    # Neutral recesses show the panel's own charcoal through the scrollwork.
    a = np.array(crop)
    r, g, b = a[:, :, :3].astype(np.float32).transpose(2, 0, 1)
    a[:, :, 3] = np.clip(np.maximum((r-b-1)*14, (r-34)*5), 0, 255).round()
    a[a[:, :, 3] == 0] = 0
    return a


def _splice(src, length, cap):
    """Join two native spans where the complete rail profiles and derivatives agree best."""
    n = src.shape[1]
    if n == length:
        return src
    # For long panels add whole matched runs, never rescale individual leaves.
    if length > n + n//2:
        src = _splice(src, n + n//2, cap)
        return _splice(src, length, cap)
    shift = n - length
    lo = max(cap, cap - shift)
    hi = min(n - cap, length - cap)
    if hi <= lo:
        # A very short control can keep only the cap tips.
        lo = hi = length//2
    points = np.arange(lo, hi+1)
    rgb = src[:, :, :3].astype(np.float32) * (src[:, :, 3:] / 255.)
    costs = np.zeros(len(points))
    for d in (-2, -1, 0, 1):
        costs += np.abs(rgb[:, points+d] - rgb[:, points+d+shift]).mean(axis=(0, 2))
    k = points[costs.argmin()]
    out = np.concatenate((src[:, :k], src[:, k+shift:]), axis=1)
    for i, t in ((-1, .25), (0, .75)):
        out[:, k+i] = np.rint(src[:, k+i]*(1-t) + src[:, k+shift+i]*t)
    return out


@lru_cache(maxsize=256)
def _rail(side, length):
    w, h = _trim.size
    a = _extract(_trim.crop(((0, 0, w, BAND), (0, h-BAND, w, h),
                             (0, 0, BAND, h), (w-BAND, 0, w, h))[side]))
    if side < 2:
        if length >= 2*(CAP+JEWEL):
            left = _splice(a[:, :w//2], length//2, CAP)
            right = _splice(a[:, w//2:], length-length//2, CAP)
            a = np.concatenate((left, right), axis=1)
        else:
            a = _splice(a, length, min(CAP, length//2))
    else:
        a = _splice(a.transpose(1, 0, 2), length, CAP).transpose(1, 0, 2)
    return Image.fromarray(a)


def frame(size, scale=1):
    """RGBA trim only. Each edge retains its own native orientation and complete caps."""
    x, y = size
    s = min(scale, x/40, y/40)
    if s <= 0:
        raise ValueError(size)
    w, h = round(x/s), round(y/s)
    out = Image.new("RGBA", (w, h))
    out.paste(_rail(0, w))
    out.paste(_rail(1, w), (0, h-BAND))
    for side, dx in ((2, 0), (3, w-BAND)):
        out.paste(_rail(side, h).crop((0, BAND, BAND, h-BAND)), (dx, BAND))
    return out if size == out.size else out.resize(size, Image.Resampling.LANCZOS)


def panel(size, scale=1):
    return Image.alpha_composite(stone(size), frame(size, scale))
