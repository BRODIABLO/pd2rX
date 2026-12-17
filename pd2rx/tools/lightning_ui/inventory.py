"""Compile R3 inventory from Pass 2 plus the two native swap sheets.

LIGHTNING_R2 points at the extracted corrections pack, as for panels.py.
--before is the Pass 2 source root. --native is a CASC extract rooted at data/.
The optional proof uses Exocet as a label proxy. All in-game labels stay live.
"""
import argparse
from hashlib import sha256
from pathlib import Path
import re
import struct

from PIL import Image, ImageDraw, ImageFont

from panels import LAY, UI, R, load
from r2 import stone
from skills_quests import tab

SWAP = "panel/pd2rx/lightning/inventory_swap"
SHELL = "panel/pd2rx/lightning/inventory_shell"
NATIVE = (
    ("panel/inventory/tab", "e35a6eef1de5537759b99d284c259f3599b9b762d6dd0a58c78d70accf8dd1ee"),
    ("controller/panel/inventorypanel/v2/weaponswap", "0e3a16fc4ae0dbf7e4674411be1075e49a761430b677e537c35c3172f7ff4a64"),
)
# Screen left is slot_right_arm. Use the visible well, including the pad's
# 12px bevel on each side. The parent applies its own .79 scale after layout.
GROUPS = (((108, 176), (860, 176)), ((212, 121), (982, 122)))
WIDTH = (196, 220)
BACKGROUND = (
    ("panel/pd2r/inventory_background", "panel/pd2r/inventory_classic_background"),
    ("controller/panel/pd2r/inventorybg", "controller/panel/pd2r/inventorybg_classic"),
)
EXT = (".sprite", ".lowend.sprite")


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def background(before, out, name, pad, classic):
    rel = UI / (name + EXT[0])
    _, source, width, n = load(before / rel)
    assert n == 1 and (width, source.height) == ((1015, 1792) if pad else (1162, 1853))
    layer = source.crop((0, 0, width, source.height))
    if pad:
        # Expose the stone shell above the grid. The first rail is at y849.
        # The original shadow under the last row needs no extra artwork.
        layer.paste((0, 0, 0, 0), (383, 823, 637, 849))
        if not classic:
            # Remove the old tab outlines only. Native well rails start at 134/135.
            for box in ((7, 84, 244, 134), (777, 83, 1014, 135)):
                layer.paste((0, 0, 0, 0), box)
    else:
        # Restore the original stone above and below the grid. Keep both
        # borders (y896 and y1680), the equipment wells and gold bar intact.
        field = stone(layer.size)
        for box in ((16, 161, 107, 241), (1056, 161, 1146, 241),
                    (105, 181, 309, 230), (855, 181, 1061, 230),
                    (456, 870, 710, 896), (453, 1681, 714, 1702)):
            layer.paste(field.crop(box), box[:2])
    for ext in EXT:
        rel = UI / (name + ext)
        raw, atlas, fw, count = load(before / rel)
        assert count == 1
        atlas.paste(layer.resize((fw, atlas.height), R))
        body = atlas.tobytes()
        write(out / rel, raw[:40] + body + raw[40+len(body):])


def swap_frames(native, pad):
    source, expected = NATIVE[pad]
    raw, atlas, fw, count = load(native / "hd/global/ui" / (source + EXT[0]))
    assert count == 2 and sha256(raw).hexdigest() == expected
    width = WIDTH[pad]
    frames = []
    for index in range(2):
        # Desktop frame 0 and controller frame 1 select set I.
        active = index ^ int(pad)
        layer = Image.new("RGBA", (width, 56))
        layer.paste(stone((width, 48)))
        for half in range(2):
            layer.alpha_composite(tab((width//2, 48), active == half), (half*width//2, 0))
        # Reuse the actual blue selection jewel at native density. Keep it
        # within the focus footprint and clear of the first equipment pixel.
        cx = index*(fw+2) + (161 if active else (55 if pad else 54))
        jewel = atlas.crop((cx-10, 36, cx+11, 57))
        mask = Image.new("L", jewel.size)
        ImageDraw.Draw(mask).polygon(((10, 0), (20, 10), (10, 20), (0, 10)), fill=255)
        jewel.putalpha(Image.composite(jewel.getchannel("A"), Image.new("L", jewel.size), mask))
        layer.alpha_composite(jewel, ((2*active+1)*width//4-10, 35))
        frames.append(layer)
    return frames


def swap_sheet(native, out, pad):
    frames = swap_frames(native, pad)
    for density, ext in enumerate(EXT, 1):
        fw, h = WIDTH[pad]//density, 56//density
        atlas = Image.new("RGBA", (2*(fw+2), h))
        for idx, frame in enumerate(frames):
            atlas.paste(frame.resize((fw, h), R), (idx*(fw+2), 0))
        payload = atlas.tobytes()
        head = struct.pack("<4sHH8I", b"SpA1", 31, fw, atlas.width, h, 0, 2, 0, 0, len(payload), 4)
        write(out / UI / (SWAP + ("_pad" if pad else "") + ext), head + payload)


def layout(before, out, pad):
    rel = LAY / ("controller" if pad else "") / "playerinventoryexpansionlayouthd.json"
    text = (before / rel).read_bytes().decode("utf-8")
    width = WIDTH[pad]

    def place(name, x, y, w=None, h=None):
        nonlocal text
        rect = f'{{ "x": {x}, "y": {y}'
        if w is not None:
            rect += f', "width": {w}, "height": {h}'
        rect += " }"
        prefix = rf'("name": "{name}",\s*"fields": \{{\s*"rect": )'
        text, matches = re.subn(prefix + r"\{[^}]*\}", lambda m: m[1]+rect, text)
        assert matches == 1, name

    for side, (x, y) in enumerate(GROUPS[pad]):
        arm, label = ("left", "right") if side else ("right", "left")
        for suffix in ("", "_selected"):
            place(f"background_{arm}_arm{suffix}", x, y)
        place(f"text_i_{label}", x, y, width//2, 48)
        place(f"text_ii_{label}", x+width//2, y, width//2, 48)
        if pad:
            place(f"WeaponSwap{arm.title()}Legend", x, 69, width, 48)
        else:
            place(f"weaponswap_{arm}_arm", x, y, width, 56)
    old = "Controller/Panel/InventoryPanel/V2/WeaponSwap" if pad else r"PANEL\\Inventory\\Tab"
    assert text.count(old) == 4
    write(out / rel, text.replace(old, SWAP + ("_pad" if pad else "")).encode("utf-8"))


def preview(before, out, folder, font_path, pad):
    """Compose decoded output at HD panel coordinates. No engine interaction."""
    folder.mkdir(parents=True, exist_ok=True)
    font = ImageFont.truetype(str(font_path), 32)
    title = "controller" if pad else "desktop"
    _, atlas, fw, _ = load(out / UI / (SWAP + ("_pad" if pad else "") + EXT[0]))
    for state in ("I", "II", "classic"):
        layer = load(out / UI / (BACKGROUND[pad][state == "classic"] + EXT[0]))[1]
        if pad:
            shell = load(before / UI / (SHELL + EXT[0]))[1]
            image = Image.new("RGBA", (1408, 1878))
            image.alpha_composite(shell, (144, 0))
            image.alpha_composite(layer, (196, 43))
        else:
            image = layer
        if state != "classic":
            active = int(state == "II")
            x0 = (active ^ int(pad)) * (fw+2)
            frame = atlas.crop((x0, 0, x0+fw, atlas.height))
            for x, y in GROUPS[pad]:
                image.alpha_composite(frame, (x, y))
                for idx, label in enumerate(("I", "II")):
                    color = "#e5dfca" if idx == active else "#9d9d99"
                    dx, dy, r, b = font.getbbox(label)
                    ImageDraw.Draw(image).text((x+fw*(idx*2+1)//4-(dx+r)//2, y+23-(dy+b)//2),
                                               label, font=font, fill=color)
        image.alpha_composite(load(before / UI / "panel/pd2r/inventory_charm_tint.sprite")[1],
                              (216, 1285) if pad else (93, 1289))
        if pad:
            image = image.crop((144, 0, 1264, 1878))
        image.save(folder / f"{title}-{state}.png")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("before", "native", "out", "proof", "font"):
        parser.add_argument("--"+key, type=Path, required=key not in ("proof", "font"))
    args = parser.parse_args()
    if args.proof and not args.font:
        parser.error("--proof needs --font pointing to the supplied Exocet OTF")
    for pad in (False, True):
        for classic, name in enumerate(BACKGROUND[pad]):
            background(args.before, args.out, name, pad, classic)
        swap_sheet(args.native, args.out, pad)
        layout(args.before, args.out, pad)
        if args.proof:
            preview(args.before, args.out, args.proof, args.font, pad)


if __name__ == "__main__":
    main()
