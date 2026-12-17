"""Offline R6 inventory checks. Optional --before compares to the Pass 2 root."""
import argparse
from pathlib import Path
import struct

from masters import source
from verify_options import UI, LAY, EXT, jsonc, signature


def check_tabs(path, pad, scale):
    fw, h, count, raw = signature(path)
    assert (fw, h, count) == ((220 if pad else 196)//scale, 56//scale, 2), path
    w = struct.unpack_from("<I", raw, 8)[0]
    assert w == 2*(fw+2)
    for idx in range(count):
        offset = (fw+2)*idx
        active = idx ^ int(pad)
        warm = [0, 0]
        for y in range(h):
            line = 40+4*(w*y+offset)
            assert raw[line+4*fw:line+4*(fw+2)] == bytes(8)
            for x in range(fw):
                r, g, b, a = raw[line+4*x:line+4*x+4]
                if y >= 48//scale:
                    assert not (r or g or b or a), (path, "residual jewel mount")
                    continue
                assert b <= r+8 and a == 255, (path, "blue selection or open border")
                if y in (0, 48//scale-1):
                    assert r > b+25, (path, "incomplete horizontal edge")
                if 9 <= y*scale <= 33 and 10 <= (x*scale) % (fw*scale//2) < fw*scale//2-10:
                    assert a >= 252
                    warm[2*x//fw] += r-b
        assert warm[active] > warm[1-active]+fw*20, path



def check_tint(path, scale):
    pitch = 98//scale
    fw, h, frames, raw = signature(path)
    assert (fw, h, frames) == (pitch*10, pitch*4, 1)
    neutral = raw[40:44]
    assert neutral[3] == 44
    # Only engraving changes the neutral taupe. No sample rail, gold control
    # or ordinary inventory row can be present on this shared local layer.
    margin = 4//scale
    marks = [0]*40
    for y in range(h):
        for x in range(fw):
            pos = 40+(y*fw+x)*4
            if min(x%pitch, y%pitch, pitch-1-x%pitch, pitch-1-y%pitch) < margin:
                assert raw[pos:pos+4] == neutral, (path, x, y)
            if raw[pos+3] > 54:
                marks[(y//pitch)*10+x//pitch] += 1
    assert all(marks[i] > 100 for i in (4, 5)) and not any(marks[:4]+marks[6:10])
    assert .02 < sum(marks)/(fw*h) < .1
    assert sum(marks[30:]) > 200, "missing lower arches"


def check_background(path, prior, pad, classic, scale, center, bottom):
    fw, h, count, raw = signature(path)
    assert (fw, h, count) == ((1015 if pad else 1162)//scale, (1792 if pad else 1853)//scale, 1)
    w = struct.unpack_from("<I", raw, 8)[0]

    def metal(y, left, right):
        line = 40+4*w*y
        return [x for x in range(left, right) if raw[line+4*x+3] > 90 and
                raw[line+4*x]-raw[line+4*x+2] > 12]

    # The two horizontal borders belong to the grid. The adjacent stone
    # and controller cutout must contain no gold scrollwork. Allow the
    # downsampling filter to blend the edge pixels on low-end sheets.
    x, radius = center//scale, 135//scale
    top = bottom-784
    for row in ((top-1)//scale, bottom//scale-1):
        assert len(metal(row, x-radius, x+radius)) >= 250//scale, path
    margin = 2 if scale == 2 else 0
    for start, stop in ((top-27, top-1), (bottom, bottom+(27 if pad else 21))):
        for row in range(start//scale+margin, stop//scale-margin):
            assert not metal(row, x-radius, x+radius), (path, "inventory ornament", row)
    if not pad:
        if not classic:
            # The real Cosmetics tabs are separate widgets. If unsupported,
            # the game must have a clean field for its centered fallback title.
            assert not any(metal(row, 247//scale, 930//scale)
                           for row in range(52//scale, 134//scale)), "painted Cosmetics tabs"
        for left, right in ((20, 98), (1066, 1141)):
            assert not any(metal(yy, left//scale, right//scale)
                           for yy in range(164//scale, 239//scale)), path
    if not prior:
        return
    # Outside these rectangles, including cell faces, rails, gold bar
    # and perimeter, require the Pass 2 bytes. Allow the low-end filter halo.
    if pad:
        changed = [(383, 823, 637, 849)]
        if not classic:
            changed.extend([(7, 84, 244, 134), (777, 83, 1014, 135)])
    else:
        changed = [(16, 161, 107, 241), (1056, 161, 1146, 241),
                   (105, 181, 309, 230), (855, 181, 1061, 230),
                   (456, 870, 710, 896), (453, 1681, 714, 1702)]
        if not classic:
            changed.append((247, 52, 930, 134))
    old = bytearray(prior.read_bytes())
    halo = 3 if scale == 2 else 0
    for x0, y0, x1, y1 in changed:
        for row in range(y0//scale-halo, (y1+scale-1)//scale+halo):
            a = 40+4*(row*w+max(0, x0//scale-halo))
            b = 40+4*(row*w+min(w, (x1+scale-1)//scale+halo))
            old[a:b] = raw[a:b]
    assert old == raw, f"Changed beyond inventory correction regions: {path}"


def verify(root, before=None):
    root = Path(root)
    before = Path(before) if before else None
    for scale, ext in enumerate(EXT, 1):
        check_tint(root/UI/("panel/pd2r/inventory_charm_tint"+ext), scale)
    for pad in (False, True):
        folder = LAY / ("controller" if pad else "")
        original = folder / "playerinventoryoriginallayouthd.json"
        expansion = folder / "playerinventoryexpansionlayouthd.json"
        owner = root if (root/original).exists() else before
        base, child = jsonc(owner/original), jsonc(root/expansion)
        assert child["basedOn"].lower().replace("\\", "/") == original.relative_to(LAY).as_posix()
        inherited = {w["name"]: w.get("fields", {}) for w in base["children"]}
        live = {w["name"]: w for w in child["children"]}
        grid = inherited["grid"]
        assert grid["cellCount"] == {"x": 10, "y": 8}
        assert not live["grid"].get("fields") and not live["charm_tint"].get("fields")
        assert inherited["charm_tint"]["filename"].lower().replace("\\", "/") == "panel/pd2r/inventory_charm_tint"
        assert inherited["charm_tint"]["rect"] == dict(x=grid["rect"]["x"], y=grid["rect"]["y"]+392)
        ox, oy = 0, 0
        if pad:
            bounds, layer = base["fields"]["rect"], inherited["background"]
            assert bounds["scale"] == .79 and layer["anchor"] == {"x": .5, "y": .5}
            ox = bounds["width"]//2 + layer["rect"]["x"]
            oy = bounds["height"]//2 + layer["rect"]["y"]
            assert (ox, oy) == (196, 43)
            assert inherited["InventoryStone"]["rect"] == dict(x=144, y=0)
        center = grid["rect"]["x"] + 490 - ox
        bottom = grid["rect"]["y"] + 784 - oy
        assert (center, bottom) == ((510, 1634) if pad else (583, 1681))
        alias = "panel/pd2rx/lightning/inventory_swap" + ("_pad" if pad else "")
        width = 220 if pad else 196
        modified = set()
        for side, (arm, label) in enumerate((("right", "left"), ("left", "right"))):
            slot = inherited[f"slot_{arm}_arm"]["rect"]
            assert (slot["width"], slot["height"]) == (196, 392)
            assert not live[f"slot_{arm}_arm"].get("fields")
            x = slot["x"] + (slot["width"]-width)//2
            y = (oy+134+side if pad else slot["y"])-56
            for suffix, index in (("_selected", int(pad)), ("", 1-int(pad))):
                name = f"background_{arm}_arm{suffix}"
                modified.add(name)
                fields = live[name]["fields"]
                assert fields["rect"] == dict(x=x, y=y) and fields["filename"] == alias
                assert fields.get("frame", 0) == index
            for idx, token in enumerate(("i", "ii")):
                name = f"text_{token}_{label}"
                modified.add(name)
                fields = live[name]["fields"]
                assert fields["text"] == token.upper() and fields["style"] == "$StyleWeaponSwapTabs"
                assert fields["rect"] == dict(x=x+idx*width//2, y=y, width=width//2, height=48)
            if pad:
                name = f"WeaponSwap{arm.title()}Legend"
                assert live[name]["type"] == "ButtonLegendWidget"
                assert live[name]["fields"]["presets"] == [{"action": "option4"}]
                assert live[name]["fields"]["rect"] == dict(x=x, y=69, width=width, height=48)
            else:
                name = f"weaponswap_{arm}_arm"
                assert live[name]["type"] == "FocusableWidget"
                assert live[name]["fields"]["rect"] == dict(x=x, y=y, width=width, height=56)
            modified.add(name)
        if before:
            # No other expansion changes, including the animated reward widget,
            # controller navigation and live colors. Only inherited geometry is used.
            prior = jsonc(before/expansion)
            for tree in (prior, child):
                for obj in tree["children"]:
                    if obj["name"] in modified:
                        del obj["fields"]["rect"]
                        if obj["name"].startswith("background_"):
                            del obj["fields"]["filename"]
            assert prior == child
            original_tree = jsonc(before/original)
            if not pad:
                # The desktop button pass can replace just these four filenames.
                # Require all four to move together, preserving each field otherwise.
                names = {"CosmeticsTab"+kind+state for kind in ("Inventory", "Cosmetics")
                         for state in ("", "On")}
                targets = {inherited[name]["filename"] for name in names}
                old = r"PANEL\pd2r\cosmetics_tab"
                assert targets in ({old}, {"panel/pd2rx/lightning/cosmetics_tab"})
                for node in original_tree["children"]:
                    if node["name"] in names:
                        assert node["fields"]["filename"] == old
                        node["fields"]["filename"] = inherited[node["name"]]["filename"]
            assert original_tree == base
        for scale, ext in enumerate(EXT, 1):
            check_tabs(root/UI/(alias+ext), pad, scale)
            for classic, background in enumerate((live["background"]["fields"], inherited["background"])):
                relative = UI / (background["filename"].lower().replace("\\", "/")+ext)
                check_background(source(root, relative), before/relative if before else None,
                                 pad, classic, scale, center, bottom)
    return "Inventory: 4 inherited layout variants, 8 backgrounds, both Gothic tints and 4 jewel-free two-state sheets passed."


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path.cwd())
    parser.add_argument("--before", type=Path)
    args = parser.parse_args()
    print(verify(args.root, args.before))
