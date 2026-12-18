"""Pass 6 control artwork. All frame numbers and live symbols belong to callers.

Use LIGHTNING_R6 for the unpacked consolidated package. The reference supplies
the two fissure branches only. Corners and borders are drawn at output density.
"""
from functools import lru_cache
import hashlib
import os
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

STATES = {
    # interior light, fissure intensity, metal exposure
    "normal": (0, 0, .74),
    "selected": (1, 1, 1.11),
    "hover": (.50, .38, 1.01),
    "focus": (.66, .51, 1.08),
    "pressed": (.31, .76, .87),
    "disabled": (-.3, 0, .39),
    "selected_pressed": (.62, .90, .97),
    "selected_hover": (1.30, 1.15, 1.20),
    "selected_disabled": (.08, .24, .47),
    "selected_focus": (1.32, 1.16, 1.22),
}
_RESAMPLE = Image.Resampling.LANCZOS


@lru_cache(maxsize=3)
def _input(name, expected):
    path = Path(os.environ["LIGHTNING_R6"])/name
    if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise ValueError(f"Unexpected control artwork: {path}")
    return Image.open(path).convert("RGB")


@lru_cache(maxsize=1)
def _branches():
    """Separate heat from the charcoal, explicitly excluding label and frame."""
    ref = _input("references/current-r5/selected-cinder-fissures.webp",
                 "da1601845a21440a9037e0fe32cae9941ce813dfe553d67356e11ea4675cef1e")
    assert ref.size == (1405, 304)
    result = []
    for box, outline in (
        ((377, 94, 705, 256), [(12, 52), (33, 3), (222, 10), (239, 92),
                               (327, 111), (327, 162), (31, 162), (30, 134),
                               (8, 120)]),
        ((1050, 120, 1309, 256), [(0, 120), (60, 103), (103, 44), (254, 14),
                                 (258, 96), (224, 114), (220, 136), (0, 136)]),
    ):
        piece = ref.crop(box)
        mask = Image.new("L", piece.size)
        ImageDraw.Draw(mask).polygon(outline, fill=255)
        a = np.asarray(piece, dtype=np.float32)
        heat = np.clip((a[:, :, 0]-a[:, :, 2]-9)/29, 0, 1)
        heat *= np.asarray(mask.filter(ImageFilter.GaussianBlur(2)))/255.
        light = np.maximum(a-[19, 15, 11], 0)*heat[:, :, None]
        result.append(Image.fromarray(light.clip(0, 255).astype('uint8')))
    return result


@lru_cache(maxsize=128)
def _cinders(size):
    w, h = size
    out = np.zeros((h, w, 3), np.float32)
    for side, src in enumerate(_branches()):
        width = max(1, min(round(w*(.48 if not side else .42)), round(h*(1.9 if not side else 1.51))))
        height = max(1, min(round(h*(.87 if not side else .74)), round(width*.8)))
        # Keep the white-hot core visible in the very small Act selectors.
        base = src.resize((width, height), _RESAMPLE)
        peak = src.filter(ImageFilter.MaxFilter(3)).resize((width, height), _RESAMPLE)
        local = np.maximum(np.asarray(base, np.float32)*1.24, np.asarray(peak, np.float32)*.71)
        start = w-width if side else 0
        out[h-height:, start:start+width] += local
    return out


def effect(image, state, mask=None):
    """Add internal light only. Keep source coverage, glyphs and alert colours.

    The caller supplies the correct native state and any more specific face mask.
    No extra frame or new state is created for hover-only or momentary controls.
    """
    warmth, intensity, _ = STATES[state]
    output = image.convert("RGBA")
    if not intensity:
        return output
    a = np.array(output)
    rgb = a[:, :, :3].astype(np.float32)
    r, g, b = rgb.transpose(2, 0, 1)
    if mask is None:
        # Opaque charcoal is the receiver. Leave bright raised symbols and
        # meaningful coloured pixels alone, including delete/invalid cues.
        weight = np.clip((136-r)/78, 0, 1)
        weight[(r > 2*g+20) | (b > r+16) | (g > r+12)] = 0
    else:
        if mask.size != output.size:
            raise ValueError("The face mask must match the native control.")
        weight = np.asarray(mask.convert("L"), np.float32)/255
    weight = weight * np.minimum(a[:, :, 3].astype(np.float32)/190, 1)
    light = _cinders(output.size)*intensity + np.array([8., 4., 1.])*warmth
    a[:, :, :3] = np.clip(np.rint(rgb + light*weight[:, :, None]), 0, 255)
    return Image.fromarray(a)


@lru_cache(maxsize=192)
def _engraving(size, thin):
    """Cut a single straight outline with four inward engraved quarter circles."""
    w, h = size
    ss = 5
    mask = Image.new("L", (w*ss, h*ss))
    draw = ImageDraw.Draw(mask)
    edge = (5 if thin else 8) if min(w, h) >= 44 else (5 if thin else 6)
    draw.rectangle((0, 0, w*ss-1, h*ss-1), outline=255, width=edge)
    radius = int(min(11 if thin else 16, .23*min(w, h))*ss)
    if radius >= 23:
        tile = Image.new("L", (radius+ss, radius+ss))
        ink = ImageDraw.Draw(tile)
        offset = edge + (6 if thin else 9)
        stroke = 4 if thin else 5
        end = radius
        ink.line([(offset, end), (offset, offset), (end, offset)], fill=244, width=stroke)
        arc = int(radius*.84)
        ink.arc((-arc, -arc, arc, arc), 0, 90, fill=244, width=stroke)
        if radius >= 38:
            half = (offset+arc)//2
            ink.line([(half, offset), (half, half), (offset, half)], fill=217, width=stroke)
        for j in range(4):
            corner = tile.rotate(90*j)
            x = (w*ss-corner.width) if j in (2, 3) else 0
            y = (h*ss-corner.height) if j in (1, 2) else 0
            mask.paste(255, (x, y, x+corner.width, y+corner.height), corner)
    return mask.resize(size, _RESAMPLE)


def tab(size, state, thin=False):
    """Produce one cell, with no label, blue jewel, socket or outer glow."""
    w, h = size
    warmth, intensity, exposure = STATES[state]
    stone = _input("donors/materials/normalized-charcoal-stone.png",
                   "b6a9e4ea8eab100d97303c456114db45bec44d89577be55638fbacdececf9dc9")
    assert w <= stone.width and h <= stone.height and min(w, h) > 0
    grain = np.asarray(stone.crop((0, 0, w, h)), dtype=np.float32)
    y, x = np.ogrid[:h, :w]
    falloff = np.minimum(np.minimum(x, w-1-x), np.minimum(y, h-1-y))
    vignette = (1-.54*np.exp(-falloff/5.))[:, :, None]
    rgb = (grain*(.68+.28*warmth)+[2., 1., 1.])*vignette
    rgb += np.maximum(warmth, 0)*np.array([9., 4.9, 1.8])*(.55+.60*y/h)[:, :, None]
    if intensity:
        rgb += _cinders(size)*intensity
    coverage = np.asarray(_engraving(size, thin), dtype=np.float32)[:, :, None]/255
    # Irregular highlights on aged metal, with a bright top lip and dark return.
    grain_gain = np.clip((grain[:, :, 0]-10)*.014, -.13, .17)
    light = (.97 + .08*np.cos(x*.19+y*.31) + .09*np.sin(x*.046+y*.086) + grain_gain)
    light = light * np.where((x == 0) | (x == w-1), .82, 1)
    metal = light[:, :, None]*np.array([201., 154., 96.])*exposure
    result = np.rint(rgb*(1-coverage) + metal*coverage).clip(0,255)
    return Image.fromarray(result.astype('uint8')).convert("RGBA")
