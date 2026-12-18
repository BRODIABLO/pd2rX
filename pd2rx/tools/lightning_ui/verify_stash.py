"""Offline checks for the Lightning stash sprites and optional pinned Compendium stack.

Use --worktree for a standalone verification. With --diablo, verify both original
bank layouts and compare every card foreground to the pinned live-art inputs.
"""
import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import re
import struct
from PIL import Image, ImageChops


ROOT = "pd2rX.mpq/data/hd/global/ui/"
U = ROOT + "panel/pd2rx/collection/unified/"
CARDS = re.compile(r"compendium/(owned|missing)([012])_(\d+)\.sprite")


def digest(raw):
    return sha256(raw).hexdigest()


def image(raw):
    magic, version, fw, w, h, _, n, _, _, length, fmt = struct.unpack_from("<4sHH8I", raw)
    assert (magic, version, fmt) == (b"SpA1", 31, 4)
    assert n > 0 and fw * n <= w < (fw+1)*n and length == w*h*4 == len(raw)-40
    return Image.frombytes("RGBA", (w, h), raw[40:])


def difference(lhs, rhs):
    r, g, b, a = ImageChops.difference(lhs, rhs).split()
    return ImageChops.lighter(ImageChops.lighter(r, g), ImageChops.lighter(b, a))


def signature(records):
    return digest("".join(target+" "+meta["sha256"]+"\n" for target, meta in sorted(records.items())).encode())


NATIVE = "files/data/hd/global/ui/"
MOUSE = "panel/stash/"
PAD = "controller/panel/stash/v2/"
# Exact R3 Brilliant object hashes. The tall cell was recovered as artwork only,
# so check its RGBA pixels separately without assuming an archived sprite.
RECOVERED = {
    "cube-grid.sprite": "ac9a1fa4d43ef7ea6788946afd6db7fa309c037b00a6bc9160dfc8251a285c9a",
    "cube-grid.lowend.sprite": "5a77fb00257609490efad4f2771495b380051eb2cdef1573a0d529f67ef3ecd1",
    "cube-locked.sprite": "8e187ae77dfba8d6437920a2783e821aef7b82beb5d3c64b5118cc3245612a7f",
    "cube-locked.lowend.sprite": "ac59acac90915a2ec07f597186f82b0750caa7ea04f46956235ac2a277eba296",
    "cube-trim.sprite": "8e1c8c09c419b8896b7126ff68c1d8da9e5e3cef703e258ed890bc9685f460c4",
    "cube-trim.lowend.sprite": "ffb98ea10e442412f33c798c5017362cdbd37d256ffdac4cd1c52c568a089d36",
    "slot-98.sprite": "518cd3222eae6ae0d6053307f1584ab085366cc0fb08fd287f338fd03d5e140b",
    "slot-98.lowend.sprite": "f76ecfab3a02abc10c69b55579bb6f85eaa9ececa9c0577ac91394e32844b16b",
}
TALL = "b0f4b632bb65b9a14e75e63ddde5932932fcea3c2c234ce60f0b33b98f4683b3"
CONTOURS = {
    "found": ((408, 386), "60ca2f353c672098041c7fc46e6dc74fdf3b2a24154d534b6142a15e037ce24a"),
    "missing": ((408, 386), "3b4e3d28c35b61e956e59f96b1a9517988d400e507a9bc4a7bfb74a79ea55a82"),
    "sets/plaque": ((628, 76), "4365c6293ae20dda9bda4d194c012bbcdf5c1508b1d296e24ad484843d809f8c"),
}


def nodes(parent):
    return {c["name"]: c for c in parent["children"]}


def rect(node):
    return node.get("fields", {}).get("rect", {})


def xy(node):
    r = rect(node)
    return r.get("x", 0), r.get("y", 0)


def alias(node):
    return node["fields"]["filename"].lower().replace("\\", "/")


def check_thin_bank(layout):
    bank = nodes(json.loads(layout))
    group = bank["advancedstash_horadriccube"]
    cover, grid = (nodes(group)["horadriccube_"+part] for part in ("cover", "grid"))
    cube = nodes(bank["CubeCells"])
    origin = xy(bank["background"])
    assert origin == xy(bank["CubeCells"]) == (-174, 0) and xy(group) == (0, 0)
    assert xy(cover) == xy(grid) == (506, 802)
    assert set(cube) == {"cube-grid", "cube-trim"}
    for obj, part, pos, size in [(cover, "cube-locked", (506, 802), (392, 392)),
                                 (cube["cube-grid"], "cube-grid", (680, 802), (392, 392)),
                                 (cube["cube-trim"], "cube-trim", (656, 798), (440, 400))]:
        assert xy(obj) == pos and (rect(obj)["width"], rect(obj)["height"]) == size
        assert alias(obj) == "panel/pd2rx/collection/unified/"+part
    assert tuple(a+b for a, b in zip(xy(cube["cube-grid"]), origin)) == xy(cover)
    body = nodes(bank["CollectionBody"])
    assert "SetBanner" not in body and alias(body["SetPlaque"]) == "panel/pd2rx/collection/sets/plaque"
    assert rect(body["SetPlaque"]) == dict(x=562, y=288, width=628, height=76)
    assert rect(body["SetName"]) == dict(x=594, y=294, width=564, height=56)
    assert body["SetName"]["fields"]["style"]["fontColor"] == dict(r=102, g=206, b=112, a=255)

    for group, square, tall in [("BasicCells", 100, 0), ("advancedstash_gemsCells", 35, 0),
                                ("advancedstash_runesCells", 33, 0), ("advancedstash_materialsCells", 27, 8)]:
        sizes = Counter()
        for name, cell in nodes(bank[group]).items():
            if name.startswith("Cell"):
                w, h = rect(cell)["width"], rect(cell)["height"]
                expected = "joined-tall" if h == 196 else "slot-98"
                assert alias(cell) == "panel/pd2rx/collection/unified/"+expected
                sizes[w, h] += 1
        assert sizes == Counter({(98, 98): square, (98, 196): tall})


def check_native(worktree, get):
    def sheet(key, ext=".sprite"):
        return image((worktree/NATIVE/(key+ext)).read_bytes())

    for ext in (".sprite", ".lowend.sprite"):
        source = image(get(U+"cube-locked"+ext))
        native = sheet(MOUSE+"additionalstash/horadriccubecover", ext)
        assert native.size == ((392, 393) if ext == ".sprite" else (196, 196))
        assert native.crop((0, 0, *source.size)).tobytes() == source.tobytes()
        assert native.crop((0, source.height, *native.size)).getbbox() is None

    grid = image(get(U+"cube-grid.sprite"))
    square = image(get(U+"slot-98.sprite"))
    tall = image(get(U+"joined-tall.sprite"))
    for pad, prefix in ((False, MOUSE), (True, PAD)):
        path = worktree/"files/data/global/ui/layouts"/("controller" if pad else "")/"bankexpansionlayouthd.json"
        raw = re.sub(r"//[^\n]*", "", path.read_text(encoding="utf-8-sig"))
        bank = nodes(json.loads(re.sub(r",\s*([}\]])", r"\1", raw)))
        group = bank["advancedstash_horadriccube"]
        cover, hit = (nodes(group)["horadriccube_"+part] for part in ("cover", "grid"))
        assert rect(cover) == rect(hit) == {"x": 382, "y": 784}
        assert alias(cover) == MOUSE+"additionalstash/horadriccubecover"
        bx, by = xy(bank["background"])
        x, y = xy(group)
        cx, cy = x + 382 - bx, y + 784 - by
        assert (cx, cy) == ((450, 602) if pad else (382, 784))

        def check_grid(art):
            assert art.crop((cx, cy, cx+392, cy+392)).tobytes() == grid.tobytes()

        for name in ("maps", "bossing"):
            check_grid(sheet("panel/pd2r/stash_"+name+("_pad" if pad else "")+"_background"))
        for name, texture in (("gems", "gems"), ("runes", "runes"), ("materials", "consumables")):
            key = "advancedstash_"+texture+"_console" if pad else "panel_additionalstash_"+texture
            art = sheet(prefix+"additionalstash/"+key)
            check_grid(art)
            for widget in bank["advancedstash_"+name]["children"]:
                r = rect(widget)
                x, y = r["x"]-bx, r["y"]-by
                sample = art.crop((x, y, x+r["width"], y+r["height"]))
                target = square if r["height"] == 98 else tall
                assert sample.tobytes() == target.tobytes(), (key, widget["name"], x, y)
        x, y = xy(nodes(bank["basicstash_container"])["grid"])
        for page in ("personal", "shared"):
            art = sheet(prefix+("stashpanelbg" if pad else "stashpanel_bg_")+page)
            for i in range(100):
                a, b = x-bx+(i % 10)*98, y-by+(i // 10)*98
                assert art.crop((a, b, a+98, b+98)).tobytes() == square.tobytes(), (page, i)


def check_art(get):
    for name, expected in RECOVERED.items():
        assert digest(get(U+name)) == expected, name
    tall = image(get(U+"joined-tall.sprite"))
    assert tall.size == (98, 196) and digest(tall.tobytes()) == TALL
    assert tall.resize((49, 98), Image.Resampling.LANCZOS).tobytes() == get(U+"joined-tall.lowend.sprite")[40:]
    for name, (size, contour) in CONTOURS.items():
        key = ROOT+"panel/pd2rx/collection/"+name
        hd = image(get(key+".sprite"))
        small = image(get(key+".lowend.sprite"))
        assert hd.size == size and digest(hd.getchannel("A").tobytes()) == contour, name
        assert small.size == tuple(n//2 for n in size)
        assert hd.resize(small.size, Image.Resampling.LANCZOS).tobytes() == small.tobytes()
    for name, expected in [("tabs", 5), ("set_all", 5), ("maptier", 5), ("transmutebutton-stash", 3)]:
        for ext in (".sprite", ".lowend.sprite"):
            raw = get(U+name+ext)
            _, _, width, _, height, _, count = struct.unpack_from("<4sHH4I", raw)
            art = image(raw)
            assert count == expected
            frames = {art.crop((i*width, 0, (i+1)*width, height)).tobytes() for i in range(count)}
            assert len(frames) == count, name


# Independent reference from the untouched charcoal field, before any UI
# overlays. Checking only that two panels match would also pass a shared line.
PLAIN_HEADER = {
    1: "28fc195ffb4e46bec7b24c14af1794d67c796f8f824391a40ef37a75201e84bf",
    2: "ecf07833b65f59f3e5471c7841dc6ed23839dcb344642dd8527afdc86e01e479",
}


def check_headers(get):
    for ext, scale in ((".sprite", 1), (".lowend.sprite", 2)):
        box = tuple(v//scale for v in (80, 170, 1672, 196))
        for alias in (U+"storage", U+"personal-shared", U+"maps", U+"backing",
                      ROOT+"panel/pd2rx/collection/backing"):
            panel = image(get(alias+ext))
            assert digest(panel.crop(box).tobytes()) == PLAIN_HEADER[scale], alias+ext
        header = image(get(ROOT+"compendium/grail_header"+ext))
        assert panel.crop((0, 0, panel.width, 182//scale)).tobytes() == header.tobytes()
    print("Plain stone below all stash tabs verified in both qualities, including both Maps flanks.")


def verify(worktree, diablo=None):
    manifest = json.loads((worktree/"pd2rx/lightning-ui/thin.json").read_bytes())
    patch = manifest["inputs"]
    assert len(patch) == 3126
    assert all(k.startswith(ROOT) and k.endswith(".sprite") for k in patch)
    assert all(r["path"] == "pd2rx/lightning-ui/thin/"+k for k, r in patch.items())
    assert len({k.lower() for k in patch}) == len(patch)
    original = None
    if diablo:
        raw = json.loads((diablo/"scratch/20261216-lightning-ui/thin-manifest.json").read_bytes())
        original = raw["inputs"]
        assert manifest["base_sha256"] == raw["sha256"] == signature(original)
        assert manifest["ref"] == raw["ref"] and len(original) == 3291
        assert len(original | patch) == 3293 and signature(original | patch) == manifest["sha256"]
        assert all(digest((diablo/r["path"]).read_bytes()) == r["sha256"] for r in original.values())
        banks = [k for k in original if k.endswith("/bankexpansionlayouthd.json")]
        assert len(banks) == 2 and not set(banks).intersection(patch)
        for key in banks:
            check_thin_bank((diablo/original[key]["path"]).read_bytes())
        for ext, scale in ((".sprite", 1), (".lowend.sprite", 2)):
            # The surviving Gems flourish is well above the Cube, below the header.
            ornaments = image((diablo/original[U+"ornaments"+ext]["path"]).read_bytes())
            assert ornaments.getbbox()[1] >= 660//scale and ornaments.getbbox()[3] < 694//scale
        print("Both pinned bank layouts, DLLs, source sprites and final Thin fingerprint verified")

    def get(k):
        file = worktree/patch[k]["path"]
        data = file.read_bytes()
        assert digest(data) == patch[k]["sha256"], file
        return data

    check_headers(get)
    check_art(get)
    check_native(worktree, get)
    print("Restored contours, Cube donors, native cover alignment, standalone grids and control states verified")
    for suffix, scale in ((".sprite", 1), (".lowend.sprite", 2)):
        storage = image(get(U+"storage"+suffix))
        catalogue = image(get(U+"backing"+suffix))
        assert catalogue.tobytes() == storage.tobytes(), "unexpected catalogue header rail"
        assert image(get(ROOT+"panel/pd2rx/collection/backing"+suffix)).tobytes() == storage.tobytes()
        assert image(get(U+"personal-shared"+suffix)).tobytes() == storage.tobytes()
        for full, name, y in [(storage, U+"footer-storage", 1194),
                              (catalogue, U+"footer-backing", 1194),
                              (catalogue, ROOT+"compendium/grail_field", 178),
                              (catalogue, U+"catalogue_field", 182)]:
            crop = full.crop((0, y//scale, *full.size))
            assert crop.tobytes() == image(get(name+suffix)).tobytes(), name
        for name in ["maps", "backing"]:
            full = image(get(U+name+suffix))
            assert full.size == storage.size
            assert full.crop((0, 1194//scale, *full.size)).tobytes() == image(get(U+"footer-storage"+suffix)).tobytes()
        gold = image(get(U+"gold"+suffix)).getchannel("A")
        pad = 8//scale
        assert gold.crop((pad, pad, gold.width-pad, gold.height-pad)).getbbox() is None
        assert get(ROOT+"pd2rx/collection/missing"+suffix) == get(ROOT+"panel/pd2rx/collection/missing"+suffix)
    print("HD and lowend, exact footer and GrailField continuity, concealed aliases and gold clearance verified")

    base = {state: ROOT+"panel/pd2rx/collection/"+name+".sprite" for state, name in
            (("owned", "found"), ("missing", "missing"))}
    templates = {state: image(get(k)) for state, k in base.items()}
    if original:
        previous = {state: image((diablo/original[k]["path"]).read_bytes()) for state, k in base.items()}
    cards = Counter()
    for k in patch:
        art = get(k)
        im = image(art)
        if original and k in original:
            src = (diablo/original[k]["path"]).read_bytes()
            assert src[:40] == art[:40], k
        match = CARDS.fullmatch(k[len(ROOT):])
        if not match:
            continue
        state, category, record = match.groups()
        cards[state, category] += 1
        small = image(get(k[:-7]+".lowend.sprite"))
        assert small.size == (204, 193) and im.size == (408, 386)
        assert im.resize(small.size, Image.Resampling.LANCZOS).tobytes() == small.tobytes(), k
        assert im.crop((0, 0, 408, 115)).tobytes() == templates[state].crop((0, 0, 408, 115)).tobytes()
        if original:
            before = image(src)
            mask = difference(before, previous[state])
            assert mask.getbbox(), k
            assert not ImageChops.darker(mask, difference(im, before)).getbbox(), k
            assert not ImageChops.darker(mask.point([255]+[0]*255), difference(im, templates[state])).getbbox(), k
    for state in base:
        assert [cards[state, str(i)] for i in range(3)] == [477, 136, 131]
    print(f"{2*sum(cards.values())} card variants and all {len(patch)} overlay hashes verified")
    if original:
        print("Every native HD item, rune and recipe label pixel preserved. All other card pixels match new templates.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--worktree", type=Path, required=True)
    parser.add_argument("--diablo", type=Path)
    options = parser.parse_args()
    verify(options.worktree, options.diablo)
