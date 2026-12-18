"""Offline Lightning pass 3 builder for the two native banks and optional Thin overlay.

This is the last stage after Thin, Hybrid and the runeword caption renderer. Its only
inputs from the Compendium are the pinned pre-pass manifest and its original files.
Set LIGHTNING_R3 to the unpacked R3 corrections and LIGHTNING_R2 to the same folder.
Never run the legacy generators against the outputs of this stage.
"""
import argparse
from collections import Counter
from functools import lru_cache
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import struct

import numpy as np
from PIL import Image, ImageChops, ImageDraw
from r2 import PACK, frame, panel, stone
from skills_quests import tab
from button_effect import transfer

R3 = Path(os.environ.get("LIGHTNING_R3", PACK))
SHELL = (1752, 1428)
ROOT = "pd2rX.mpq/data/hd/global/ui/"
NATIVE = "files/data/hd/global/ui/"
OVERLAY = Path("pd2rx/lightning-ui/thin")
COL = "panel/pd2rx/collection/"
U = COL + "unified/"
COMP = "compendium/"
RECORD = re.compile(r"compendium/(owned|missing)([012])_(\d+)")
EXT = (".sprite", ".lowend.sprite")
LANCZOS = Image.Resampling.LANCZOS
HEADER = struct.Struct("<4sHH8I")


def digest(raw):
    return sha256(raw).hexdigest()


def dimensions(raw):
    magic, version, width, stride, height, _, count, _, _, length, fmt = HEADER.unpack_from(raw)
    assert (magic, version, fmt) == (b"SpA1", 31, 4)
    assert stride * height * 4 == length == len(raw) - HEADER.size
    assert width * count <= stride < (width + 1) * count
    return width, stride, height, count


def decode(raw):
    _, stride, height, _ = dimensions(raw)
    return Image.frombytes("RGBA", (stride, height), raw[40:])


def write(path, raw, art):
    _, w, h, _ = dimensions(raw)
    assert art.mode == "RGBA" and art.size == (w, h), (path, art.size, (w, h))
    data = raw[:40] + art.tobytes()
    path.parent.mkdir(exist_ok=True, parents=True)
    path.write_bytes(data)
    return digest(data)


def strip(frames):
    w, h = frames[0].size
    result = Image.new("RGBA", (w * len(frames), h))
    for i, image in enumerate(frames):
        assert image.size == (w, h)
        result.paste(image, (w * i, 0))
    return result


def split(raw):
    width, _, h, count = dimensions(raw)
    sheet = decode(raw)
    return [sheet.crop((i * width, 0, (i + 1) * width, h)) for i in range(count)]


def low(im, raw):
    """Resample each cell of the atlas separately. Retain any declared trailing padding."""
    fw, w, h, n = dimensions(raw)
    assert im.width % n == 0
    x = im.width // n
    out = Image.new("RGBA", (w, h))
    for i in range(n):
        cell = im.crop((i * x, 0, (i + 1) * x, im.height))
        out.paste(cell.resize((fw, h), LANCZOS), (i * fw, 0))
    return out


@lru_cache(maxsize=64)
def rim(size, scale):
    return frame(size, scale)


def control(size, state=0):
    # Thin maps N0/H1/P2/D3 and selected overlay 4. Native atlases and
    # three-mode filters translate to these roles at their call sites below.
    face = Image.alpha_composite(stone(size), tab(size, state == 4))
    return transfer(face, ("N", "H", "P", "D", "N")[state])


def copy_difference(dest, original, blank):
    # The D2R sprites store RGBA bytes directly. Preserve every non-template pixel,
    # including shadow, partially covered pixels, rune ordering and recipe captions.
    delta = ImageChops.difference(original, blank)
    r, g, b, a = delta.split()
    mask = ImageChops.lighter(ImageChops.lighter(r, g), ImageChops.lighter(b, a))
    mask = mask.point([0] + [255] * 255)
    dest.paste(original, (0, 0), mask)
    return mask.getbbox()


def inset(dest, source, box, fade=4):
    x0, y0, x1, y1 = box
    cropped = source.crop(box)
    y, x = np.ogrid[:y1-y0, :x1-x0]
    d = np.minimum(np.minimum(x, x1-x0-1-x), np.minimum(y, y1-y0-1-y))
    mask = Image.fromarray(np.minimum(255, d*255//fade).astype(np.uint8))
    dest.paste(cropped, (x0, y0), mask)


# Native objects are hash-pinned to the recovered R3 originals, not the design previews.
SHAPES = {
    "sets/plaque.lowend.sprite": "dc8b8950a74cdb49d1e75d86a33f69363efa438bc77060675ecc538c95f50ec9",
    "sets/plaque.sprite": "b889957d139e8d4203fab1b96c12b8353a593b54443e05682b5515cf13a1722a",
    "stash-brilliant/art/slot-98x196.png": "5ee19a715423222f752d667e6f805cf054a23d26ab2fef629357733105fcdd71",
    "stash-brilliant/sprites/cube-grid.lowend.sprite": "5a77fb00257609490efad4f2771495b380051eb2cdef1573a0d529f67ef3ecd1",
    "stash-brilliant/sprites/cube-grid.sprite": "ac9a1fa4d43ef7ea6788946afd6db7fa309c037b00a6bc9160dfc8251a285c9a",
    "stash-brilliant/sprites/cube-locked.lowend.sprite": "ac59acac90915a2ec07f597186f82b0750caa7ea04f46956235ac2a277eba296",
    "stash-brilliant/sprites/cube-locked.sprite": "8e187ae77dfba8d6437920a2783e821aef7b82beb5d3c64b5118cc3245612a7f",
    "stash-brilliant/sprites/cube-trim.lowend.sprite": "ffb98ea10e442412f33c798c5017362cdbd37d256ffdac4cd1c52c568a089d36",
    "stash-brilliant/sprites/cube-trim.sprite": "8e1c8c09c419b8896b7126ff68c1d8da9e5e3cef703e258ed890bc9685f460c4",
    "stash-brilliant/sprites/slot-98.lowend.sprite": "f76ecfab3a02abc10c69b55579bb6f85eaa9ececa9c0577ac91394e32844b16b",
    "stash-brilliant/sprites/slot-98.sprite": "518cd3222eae6ae0d6053307f1584ab085366cc0fb08fd287f338fd03d5e140b",
    "ten-tabs/found.lowend.sprite": "c559cc6c169677c4bb6e5d4f6a7fe4957abf7a16fb9c07d3771c35b454bdc828",
    "ten-tabs/found.sprite": "b15eee6c6982f321276b574b7a353f2a4949798bc8165ecce2e56f24070c01b8",
    "ten-tabs/missing.lowend.sprite": "7ee266d0ab61a5eb6f9abbe78038df1f0acea72e1dc40889167420d67b613da5",
    "ten-tabs/missing.sprite": "4d6b0a3b98946b6847094151c711fe7d61dd05b0a09eda4b5462076c57381a8b"
}
BRILLIANT = "stash-brilliant/sprites/"


@lru_cache(maxsize=24)
def recovered(name):
    path = R3/"audit/donors"/name
    raw = path.read_bytes()
    if digest(raw) != SHAPES[name]:
        raise ValueError(f"Unexpected R3 donor: {path}")
    if name.endswith(".sprite"):
        return decode(raw)
    return Image.open(path).convert("RGBA")


def sculpted(key):
    """Keep the original contours, alpha, bevel relief and four local etchings."""
    src = recovered(key+".sprite")
    sculpt = np.array(src)
    y = np.array(src.convert("L"), dtype=np.float32)
    # Compress the charcoal well, then open up the engraving range before the
    # bevel highlights. Found metal is slightly warmer and clearer than missing.
    stops = [0, 16, 22, 36, 74, 138, 200, 255]
    tones = {
        "ten-tabs/found": [(0, 0, 0), (8, 8, 8), (12, 12, 12), (34, 29, 24),
                           (91, 73, 54), (154, 127, 97), (207, 179, 143), (245, 229, 200)],
        "ten-tabs/missing": [(0, 0, 0), (7, 7, 7), (11, 11, 11), (32, 28, 24),
                             (74, 63, 53), (133, 113, 95), (185, 163, 140), (229, 213, 190)],
        "sets/plaque": [(0, 0, 0), (10, 10, 10), (15, 14, 13), (29, 25, 21),
                        (74, 60, 44), (139, 113, 84), (192, 164, 129), (233, 213, 181)],
    }
    for channel, curve in enumerate(zip(*tones[key])):
        sculpt[:, :, channel] = np.rint(np.interp(y, stops, curve))
    return Image.fromarray(sculpt)


def card(owned):
    # The original 408 x 386 template includes the shaped nameplate, diamond
    # center, all four curling terminals and the narrower engraved cavity.
    # Native names and live discovery sockets remain separate overlay widgets.
    return sculpted("ten-tabs/found" if owned else "ten-tabs/missing")


def build_cards(source, emit):
    counts = Counter()
    for state, name in (("owned", "found"), ("missing", "missing")):
        base = card(state == "owned")
        blank = decode(source(COL + name))
        emit(COL + name, base)
        if state == "missing":
            # Both the PANEL-prefixed template and the exact panel-less alias used
            # by plugin.cpp for concealed records resolve to the same clean card.
            emit("pd2rx/collection/missing", base, alias=COL + name)
        for key in source.records:
            kind, category, _ = RECORD.fullmatch(key).groups()
            if kind != state:
                continue
            image = base.copy()
            box = copy_difference(image, decode(source(key)), blank)
            assert box and box[0] >= 72 and box[1] >= 118 and box[2] <= 336 and box[3] <= 354, (key, box)
            # HD is the source of both variants, as in stash_pages.draw_item().
            # The old lowend template was resampled differently from the old cards.
            emit(key, image)
            counts[state, category] += 1
        assert sum(counts[state, str(i)] for i in range(3)) == 744
    assert [counts["owned", str(i)] for i in range(3)] == [477, 136, 131]
    return counts


def surfaces(emit):
    full = panel(SHELL)
    # Keep the space below both tab rows and the Set plaque clear on every
    # page. Tabs and Maps tier selectors already draw their own borders.
    footer = rim((1520, 32), .45).crop((0, 0, 1520, 8))
    full.alpha_composite(footer, ((full.width-footer.width)//2, 1216))
    # Crop all overlapping layers from one field at each quality. Resampling
    # individual crops would leave seams where the Grail header meets the body.
    small = full.resize((876, 714), LANCZOS)
    for key in (U+"storage", U+"personal-shared", U+"maps", COL+"backing", U+"backing"):
        emit(key, full, small)
    for key, y, bottom in ((COMP+"grail_header", 0, 182),
                           (COMP+"grail_field", 178, 1428),
                           (U+"catalogue_field", 182, 1428),
                           (U+"footer-storage", 1194, 1428),
                           (U+"footer-backing", 1194, 1428)):
        emit(key, full.crop((0, y, 1752, bottom)), small.crop((0, y//2, 876, bottom//2)))


@lru_cache(maxsize=16)
def cell(size=(98, 98)):
    if size == (98, 98):
        return recovered(BRILLIANT+"slot-98.sprite")
    # Joined tall is one 98 x 196 well without an internal horizontal seam.
    if size == (98, 196):
        return recovered("stash-brilliant/art/slot-98x196.png")
    if size == (94, 94):
        # PD2R's standalone map thumbnails use a 94 px face. Keep the one
        # native pixel at each edge by removing four central rows and columns.
        a = np.array(cell())
        return Image.fromarray(np.delete(np.delete(a, np.s_[47:51], axis=0), np.s_[47:51], axis=1))
    raise ValueError(size)


def tile(im, x, y, nx, ny):
    for i in range(nx):
        for j in range(ny):
            im.paste(cell(), (x + i*98, y + j*98))


def cube(key, ext=".sprite"):
    return recovered(BRILLIANT+"cube-"+key+ext)


def maps(source, emit):
    for suffix, key, size in [("", "slot-98", (98, 98)), ("-tall", "joined-tall", (98, 196))]:
        face = cell(size)
        small = (recovered(BRILLIANT+"slot-98.lowend.sprite") if not suffix
                 else face.resize((49, 98), LANCZOS))
        emit(U+key, face, small)

        def overlay(name, ext, base):
            layers = split(source(name, ext))
            if "shade" in name:
                image = base.copy()
                image.putalpha(layers[0].getchannel("A"))
                return image
            # Only the two ghost states contain baked slot art. Keep actual
            # blue placement and green/red validity overlays byte-exact.
            assert len(layers) == 5
            for i, t in ((1, 2), (4, 3)):
                image = Image.alpha_composite(base, layers[t])
                image.putalpha(layers[i].getchannel("A"))
                layers[i] = image
            return strip(layers)

        for name in (U+"mapshade"+suffix, U+"mapstate"+suffix):
            emit(name, overlay(name, EXT[0], face), overlay(name, EXT[1], small))
    # Both banks already register the 392px cover/grid at (680,802), with
    # the single 440 x 400 native trim at (656,798) in the same panel space.
    for name in ("grid", "trim", "locked"):
        emit(U+"cube-"+name, cube(name), cube(name, EXT[1]))


def filter_symbol(image, src, kind, index):
    # Keep all three filter modes visually distinct without the square silver mounting.
    mode = index // 3 if kind.endswith("-modes") else 1
    if kind.startswith("ruby"):
        points = ((49, 17), (69, 41), (68, 56), (49, 81), (29, 56), (29, 41))
    else:
        points = ((24, 25), (74, 25), (74, 37), (55, 60), (55, 77), (41, 77), (41, 60), (24, 37))
    spot = Image.new("L", src.size)
    ImageDraw.Draw(spot).polygon(points, fill=255)
    from PIL import ImageFilter
    shadow = spot.filter(ImageFilter.GaussianBlur(5))
    if mode == 0:
        # The brighter setting identifies the inclusive filter. Keep its bezel warm.
        image.paste((201, 166, 110, 255), (0, 0, *image.size), shadow.filter(ImageFilter.GaussianBlur(7)))
    elif mode == 2:
        image.paste((112, 94, 73, 255), (0, 0, *image.size), shadow)
    image.paste(src, (0, 0), spot.filter(ImageFilter.GaussianBlur(1)))


def controls(source, emit):
    for name in ("tabs", "maptier", "category", "slot", "tall", "supply", "lower_tabs", "meter",
                 "search", "next", "prev", "close", "filter-modes", "ruby-modes", "filter", "ruby",
                 "transmutebutton-stash"):
        key = U + name
        frames = []
        for i, src in enumerate(split(source(key))):
            state = i
            if name.endswith("-modes"):
                state = i % 3
            if name == "transmutebutton-stash":
                state = (0, 2, 1)[i]
            image = control(src.size, state)
            if name in ("filter", "filter-modes", "ruby", "ruby-modes"):
                filter_symbol(image, src, name, i)
            elif name in ("prev", "next"):
                inset(image, src, (12, 12, 86, 86), 14)
            elif name == "search":
                inset(image, src, (20, 11, 91, 74), 14)
            elif name == "close":
                inset(image, src, (8, 7, 50, 51))
            elif name == "transmutebutton-stash":
                inset(image, src, (14, 14, 103, 101), 5)
            frames.append(image)
        emit(key, strip(frames))
    # Thin checks the continuous inner bead and the completely transparent
    # center separately. Clear the low-end resampling fringe at the same inset.
    trim = Image.new("RGBA", (433, 98))
    ImageDraw.Draw(trim).rectangle((5, 5, 427, 92), outline=(122, 90, 56, 160))
    trim.alpha_composite(rim(trim.size, .42))
    trim.paste((0, 0, 0, 0), (8, 8, 425, 90))
    small = trim.resize((216, 49), LANCZOS)
    small.paste((0, 0, 0, 0), (4, 4, 212, 45))
    emit(U+"gold", trim, small)
    for name in ("tabs_edge", "meter_edge", "search_edge", "lower_tabs_edge"):
        key = U + name
        emit(key, transfer(rim(decode(source(key)).size, .36), "H"))
    emit(COL+"sets/plaque", sculpted("sets/plaque"))
    blanks = split(source(U+"category"))
    for key in [COMP+"grail_base"+str(i) for i in range(24)] + [U+"set_"+i for i in ("all", "common", "uncommon", "class")]:
        frames = []
        for i, (src, blank) in enumerate(zip(split(source(key)), blanks, strict=True)):
            image = control(src.size, i)
            box = copy_difference(image, src, blank)
            assert box and box[0] >= 4 and box[1] >= 4 and box[2] <= 110 and box[3] <= 72, (key, box)
            frames.append(image)
        emit(key, strip(frames))
    # Thin drops the obsolete side panels. Clear the unused medallions too.
    # Active Materials titles, separators, navigation and craft carry only
    # structural filigree. Native headings live in separate TextBoxWidgets.
    for name in ("left", "right"):
        key = U+"materials/"+name
        emit(key, Image.new("RGBA", decode(source(key)).size))


class ThinInput:
    def __init__(self, path, workspace):
        self.manifest = json.loads(path.read_bytes())
        self.files = self.manifest["inputs"]
        self.workspace = workspace
        self.records = sorted(k[len(ROOT):-7] for k in self.files
                              if k.startswith(ROOT) and k.endswith(".sprite") and RECORD.fullmatch(k[len(ROOT):-7]))
        assert len(self.records) == 1488
        assert {k.replace("owned", "missing") for k in self.records} == {k for k in self.records if "/missing" in k}
        self.fingerprint = sha256()
        for k, info in sorted(self.files.items()):
            value = digest((workspace/info["path"]).read_bytes())
            assert value == info["sha256"], k
            self.fingerprint.update((k+" "+value+"\n").encode())
        assert self.fingerprint.hexdigest() == self.manifest["sha256"]

    def __call__(self, key, ext=".sprite"):
        info = self.files[ROOT+key+ext]
        return (self.workspace/info["path"]).read_bytes()


def thin(source, destination):
    changes = {}
    def emit(key, hd, small=None, alias=None):
        for ext in EXT:
            raw = source(alias or key, ext)
            image = hd if ext == EXT[0] else (small if small is not None else low(hd, raw))
            target = ROOT + key + ext
            path = OVERLAY / target
            assert target not in changes
            value = write(destination / path, raw, image)
            changes[target] = {"path": path.as_posix(), "sha256": value}

    surfaces(emit)
    controls(source, emit)
    maps(source, emit)
    counts = build_cards(source, emit)
    merged = source.files | changes
    signature = sha256()
    for key, row in sorted(merged.items()):
        signature.update((key+" "+row["sha256"]+"\n").encode())
    data = dict(ref=source.manifest["ref"], base_sha256=source.manifest["sha256"],
                sha256=signature.hexdigest(), inputs=dict(sorted(changes.items())))
    (destination / OVERLAY.with_suffix(".json")).write_text(json.dumps(data, indent=2)+"\n", encoding="utf-8")
    print(f"Thin overlay: {len(changes)} files. {len(merged)} inputs after merge. {counts}")


PAD = "controller/panel/stash/v2/"
MOUSE = "panel/stash/"
MOD = "panel/pd2r/"
VANILLA = (
    PAD+"additionalstash/ctrl_tabs_215_tga", PAD+"stashpanelbgpersonal", PAD+"stashpanelbgshared",
    PAD+"stashpanelbg", PAD+"classic_stashpanelbg", MOUSE+"stashpanel_bg_personal", MOUSE+"stashpanel_bg_shared",
    MOUSE+"mkb_tabs_195_tga", MOUSE+"stash_leftarrow", MOUSE+"stash_rightarrow", MOUSE+"classic_stash_panel",
)


def native_assets(diablo, cache, game):
    """Read missing original stash sprites once, without writing into the game."""
    missing = [Path("hd/global/ui")/(k+ext) for k in VANILLA for ext in EXT
               if not (cache/"hd/global/ui"/(k+ext)).exists()]
    if missing:
        import sys
        sys.path.insert(0, str(diablo/"scripts/d2r-map"))
        from casc_source import Casc
        library = diablo/"local-state/runtime-control/toolkit-slots/pd2rx/d2rAI-toolkit/build/CascLib/Release/CascLib.dll"
        with Casc(game, library) as archive:
            for path in missing:
                raw = archive.read(path.as_posix())
                dimensions(raw)
                (cache/path).parent.mkdir(exist_ok=True, parents=True)
                (cache/path).write_bytes(raw)


def nodes(bank):
    return {c["name"]: c for c in bank["children"]}


def load_bank(worktree, pad, destination=None):
    path = Path("files/data/global/ui/layouts") / ("controller" if pad else "") / "bankexpansionlayouthd.json"
    data = (worktree/path).read_bytes()
    # Both stock cover widgets are displaced (+1,+2) from the open grid. Align
    # just that ImageWidget. Preserve surrounding JSONC and every hit rectangle.
    marker = b'"name": "horadriccube_cover"'
    before, body = data.split(marker)
    old = b'"rect": { "x": 383, "y": 786 }'
    aligned = b'"rect": { "x": 382, "y": 784 }'
    if old in body.split(b'"filename"', 1)[0]:
        body = body.replace(old, aligned, 1)
    assert aligned in body.split(b'"filename"', 1)[0]
    data = before + marker + body
    if destination:
        (destination/path).parent.mkdir(parents=True, exist_ok=True)
        (destination/path).write_bytes(data)
    raw = data.decode("utf-8-sig")
    return nodes(json.loads(re.sub(r",\s*([}\]])", r"\1", re.sub(r"//[^\n]*", "", raw))))


def slot_positions(kind):
    # Native PD2R overlays use the existing Shared-grid plan from make_pad_stash_art.py.
    if kind == "maps":
        return [(c, r) for r in (2, 3) for c in range(10)] + [
            (c, r) for r in range(4, 10) for c in (0, 1, 8, 9) if r != 9 or c < 8]
    return [(c, 0) for c in (0, 1, 2, 3, 6, 7, 8, 9)] + [(c, 2) for c in range(6, 10)] + [(4, 4), (5, 4)]


def native_panel(original, bank, pad, mode):
    # Keep the pad's transparent wings. Its actual frame starts at x=110.
    full = stone(original.size)
    x = 110 if pad and mode != "classic" else 0
    width = 1079 if x else original.width
    full.alpha_composite(rim((width, original.height), 1), (x, 0))
    full.putalpha(original.getchannel("A"))
    dx, dy = (2, -100) if pad else (0, 0)
    if mode in ("personal", "shared", "base"):
        grid = nodes(bank["basicstash_container"])["grid"]["fields"]
        r = grid["rect"]
        assert grid["cellCount"] == {"x": 10, "y": 10}
        tile(full, r["x"]+dx, r["y"]+dy, 10, 10)
    elif mode == "classic":
        tile(full, 248 if pad else 288, 606 if pad else 749, 6, 4)
    elif mode in ("maps", "bossing"):
        for col, row in slot_positions(mode):
            # Preserve the original map and bossing supply silhouettes in their cells.
            x, y = (159 if pad else 90)+98*col, (34 if pad else 214)+98*row
            face = cell().copy()
            inset(face, original.crop((x, y, x+98, y+98)), (4, 4, 94, 94), 4)
            full.paste(face, (x, y))
    else:
        group = bank["advancedstash_"+mode]
        for node in group["children"]:
            assert node["type"] == "AdvancedStashSlotWidget"
            r = node["fields"]["rect"]
            full.paste(cell((r["width"], r["height"])), (dx+r["x"], dy+r["y"]))

    if mode in ("personal", "shared", "base", "classic", "maps", "bossing"):
        if mode == "classic":
            gx, gy, span = (355, 1199, 380) if pad else (387, 1280, 390)
        else:
            gx, gy, span = (455, 1160, 390) if pad else (387, 1329, 390)
        full.alpha_composite(rim((span, 98), .38), (gx, gy))
        if mode == "shared":
            full.alpha_composite(rim((408, 90), .34), (gx-10, 1046 if pad else 1212))
    if mode not in ("personal", "shared", "classic", "base"):
        group = bank["advancedstash_horadriccube"]
        off = group.get("fields", {}).get("rect", {"x": 0, "y": 0})
        r = nodes(group)["horadriccube_grid"]["fields"]["rect"]
        cx, cy = dx+off["x"]+r["x"], dy+off["y"]+r["y"]
        full.paste(cube("grid"), (cx, cy))
        full.alpha_composite(cube("trim"), (cx-24, cy-4))
    return full


def native(worktree, baseline, cache, destination, source):
    result = {}
    def raw(key, ext=EXT[0]):
        if key in VANILLA:
            path = cache/"hd/global/ui"/(key+ext)
        else:
            path = baseline/NATIVE/(key+ext)
            if not path.exists():
                path = worktree/NATIVE/(key+ext)
        return path.read_bytes()

    def emit(key, hd):
        for ext in EXT:
            template = raw(key, ext)
            art = hd if ext == EXT[0] else low(hd, template)
            path = Path(NATIVE)/(key+ext)
            fw, stride, h, count = dimensions(template)
            if art.width == fw * count and stride > art.width:
                # Some native atlases have unused trailing columns.
                canvas = Image.new("RGBA", (stride, h))
                canvas.paste(art)
                art = canvas
            result[path.as_posix()] = write(destination/path, template, art)

    for pad, base in ((False, MOUSE), (True, PAD)):
        bank = load_bank(worktree, pad, destination)
        widgets = nodes(bank["advancedstash_horadriccube"])
        assert widgets["horadriccube_grid"]["fields"]["rect"] == widgets["horadriccube_cover"]["fields"]["rect"]
        sheets = {
            "personal": base+("stashpanelbgpersonal" if pad else "stashpanel_bg_personal"),
            "shared": base+("stashpanelbgshared" if pad else "stashpanel_bg_shared"),
            "classic": base+("classic_stashpanelbg" if pad else "classic_stash_panel"),
            "maps": MOD+("stash_maps_pad_background" if pad else "stash_maps_background"),
            "bossing": MOD+("stash_bossing_pad_background" if pad else "stash_bossing_background"),
        }
        if pad:
            sheets["base"] = PAD+"stashpanelbg"
        for mode, name in (("gems", "gems"), ("runes", "runes"), ("materials", "consumables")):
            sheets[mode] = base+"additionalstash/"+("advancedstash_"+name+"_console" if pad else "panel_additionalstash_"+name)
        for mode, key in sheets.items():
            emit(key, native_panel(decode(raw(key)), bank, pad, mode))

    # Controller and mouse each use two generations of the tabs. Keep the
    # two-frame active jewel, older four-frame warning tint and exact atlas size.
    for key in (PAD+"additionalstash/ctrl_tabs_215_tga", MOUSE+"mkb_tabs_195_tga", PAD+"stashtabs", MOUSE+"stash_tabs"):
        frames = []
        for i, original in enumerate(split(raw(key))):
            w, h = original.size
            selected = i % 2 == (0 if key.endswith("/stashtabs") else 1)
            rect = (w, h-11)
            art = control(rect, 4 if selected else 0)
            if i >= 2 and key.endswith("/stash_tabs"):
                art = Image.blend(art, Image.new("RGBA", rect, (130, 9, 3, 255)), .48)
            im = Image.new("RGBA", (w, h))
            im.paste(art)
            if selected:
                # Keep the original native blue marker at the center of the tab.
                im.alpha_composite(original.crop((w//2-8, h-16, w//2+8, h)), (w//2-8, h-16))
            frames.append(im)
        emit(key, strip(frames))
    for key in (MOUSE+"stash_leftarrow", MOUSE+"stash_rightarrow"):
        frames = []
        for i, original in enumerate(split(raw(key))):
            im = control(original.size, i)
            inset(im, original, (5, 6, 58, 56), 5)
            frames.append(im)
        emit(key, strip(frames))
    emit(MOD+"stash_tier_button", strip([control((88, 88), state) for state in (0, 1, 4)]))
    emit(MOD+"stash_base_slot", cell((94, 94)))
    emit(MOD+"stash_base_select", tab((94, 94), True))
    key = MOUSE+"additionalstash/horadriccubecover"
    # Keep the standalone 392x393 atlas contract. The last row is transparent,
    # so the full 392x392 cover aligns with the native grid without stretching.
    cover = Image.new("RGBA", decode(raw(key)).size)
    cover.paste(cube("locked"))
    for ext in EXT:
        template = raw(key, ext)
        image = cover if ext == EXT[0] else cube("locked", ext)
        path = Path(NATIVE)/(key+ext)
        result[path.as_posix()] = write(destination/path, template, image)
    print(f"Native bank: {len(result)} sprites")
    return result


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--diablo", type=Path, required=True)
    cli.add_argument("--worktree", type=Path, required=True)
    cli.add_argument("--output", type=Path, required=True, help="Offline staging root, separate from worktree")
    cli.add_argument("--native", type=Path, required=True, help="Cache for read-only CASC inputs")
    cli.add_argument("--game", type=Path, default=Path("C:/Games/Diablo II Resurrected"))
    cli.add_argument("--manifest", type=Path, help="Optional replacement for the frozen Thin base manifest")
    cli.add_argument("--only", choices=["native", "thin"])
    args = cli.parse_args()
    if args.output.resolve() == args.worktree.resolve():
        cli.error("Use a separate staging folder")
    baseline = args.diablo/"scratch/20261216-lightning-ui"
    source = ThinInput(args.manifest or baseline/"thin-manifest.json", args.diablo)
    if args.only != "thin":
        native_assets(args.diablo, args.native, args.game)
        native(args.worktree, baseline/"frozen", args.native, args.output, source)
    if args.only != "native":
        thin(source, args.output)


if __name__ == "__main__":
    main()
