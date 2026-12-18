"""Build the Pass 6 bank controls over a frozen, header-corrected Pass 3 tree.

Set LIGHTNING_R6 to the extracted package. Run from the Diablo workspace or
supply --base pointing to scratch/20261216-lightning-ui/thin-manifest.json.
Only changed native and Thin atlases go to the separate --out tree.
"""
from argparse import ArgumentParser
from hashlib import sha256
import json
from pathlib import Path
import struct

from PIL import Image, ImageChops, ImageDraw

NATIVE = "files/data/hd/global/ui/"
MPQ = "pd2rX.mpq/data/hd/global/ui/"
OVERLAY = "pd2rx/lightning-ui/thin/"
MANIFEST = Path("pd2rx/lightning-ui/thin.json")
LEDGER = Path("pd2rx/docs/lightning-ui/pass6/stash.json")
UNIFIED = "panel/pd2rx/collection/unified/"
HD = ".sprite"
LOW = ".lowend.sprite"
HEADER = struct.Struct("<4sHH8I")
PREVIOUS = "73157aa0619965c50f06a15e8b81164baf159feac5cf63d7fa9af40bcda99269"
BASE = "fd52422e274b2ac1cbe5c91daf9ecd8f7417028902877dade89228c2de02653b"
MAIN = ("normal", "hover", "pressed", "disabled", "selected")
ACTION = MAIN[:4]
SETS = ("all", "common", "uncommon", "class")
CATEGORY = UNIFIED+"category"
VENDOR = "panel/stash/stash_tabs"
PAD = "controller/panel/stash/v2/"


def recipes():
    """Profiles follow actual consumers. The last column is the HD face inset."""
    # The old native tab atlases leave eleven pixels for a jewel extension.
    # Keep the previous frame's visible footprint and leave this strip empty.
    yield "panel/stash/mkb_tabs_195_tga", "bank", ("normal", "selected"), 11
    yield PAD+"additionalstash/ctrl_tabs_215_tga", "bank", ("normal", "selected"), 11
    yield PAD+"stashtabs", "bank", ("selected", "normal", "selected", "normal"), 11
    # Desktop VendorPanel binds this shared atlas to Armor/Weapons/Weapons/Misc.
    # Preserve the two red warning copies even though only 0/1 are requested here.
    yield VENDOR, "secondary", ("normal", "selected", "normal", "selected"), 11
    for side in ("left", "right"):
        yield "panel/stash/stash_"+side+"arrow", "action", ACTION, 0
    # The 'On' widget points to frame 2 for all states. Off uses it for down.
    yield "panel/pd2r/stash_tier_button", "secondary", ("normal", "hover", "selected"), 0
    yield "panel/pd2r/stash_base_select", "selection", ("selected",), 0

    for stem in ("tabs", "lower_tabs"):
        yield UNIFIED+stem, "bank", MAIN, 0
        yield UNIFIED+stem+"_edge", "overlay", ("hover",), 0
    yield UNIFIED+"maptier", "secondary", MAIN, 0
    yield CATEGORY, "secondary", MAIN, 0
    for stem in [UNIFIED+"set_"+name for name in SETS]+["compendium/grail_base"+str(i) for i in range(24)]:
        yield stem, "symbol", MAIN, 0
    for stem in ("prev", "next", "close"):
        # Unreferenced fifth frame. No selected state on a momentary control.
        yield UNIFIED+stem, "action", ACTION+("unused",), 0
    yield UNIFIED+"transmutebutton-stash", "action", ("normal", "pressed", "hover"), 0
    for stem in ("filter-modes", "ruby-modes"):
        # stash_chrome.h selects 3*mode + (armed ? 2 : hover/focus ? 1 : 0).
        # Include/exclude modes persist. A mode's actual icon carries its meaning.
        active = ("selected", "selected_hover", "selected_pressed")
        yield UNIFIED+stem, "mode", ("normal", "hover", "pressed")+active+active, 0
    for stem in ("search_edge", "meter_edge"):
        yield UNIFIED+stem, "field", ("hover",), 0


def is_thin(key):
    return key.startswith((UNIFIED, "compendium/"))


def path(key, ext):
    return Path((OVERLAY+MPQ if is_thin(key) else NATIVE)+key+ext)


def sha(raw):
    return sha256(raw).hexdigest()


def signature(entries):
    return sha("".join(k+" "+row["sha256"]+"\n" for k, row in sorted(entries.items())).encode())


def read(raw):
    magic, version, width, stride, height, _, count, _, _, size, fmt = HEADER.unpack_from(raw)
    assert (magic, version, fmt) == (b"SpA1", 31, 4)
    assert stride*height*4 == size == len(raw)-HEADER.size
    assert width*count <= stride < (width+1)*count
    atlas = Image.frombytes("RGBA", (stride, height), raw[HEADER.size:])
    frames = [atlas.crop((i*width, 0, (i+1)*width, height)) for i in range(count)]
    return atlas, frames


def symbol_mask(face, blank):
    """Protect the exact old symbol, including any partial coverage and shadows."""
    r, g, b, a = ImageChops.difference(face, blank).split()
    delta = ImageChops.lighter(ImageChops.lighter(r, g), ImageChops.lighter(b, a))
    box = delta.getbbox()
    assert box and min(*box[:2], face.width-box[2], face.height-box[3]) >= 1
    return delta.point([0]+[255]*255)


def effect_mask(face, key):
    """Expose only the recessed material around the native legend."""
    w, h = face.size
    border = 2 if h < 60 else 4
    x = round(w*(.17 if "arrow" in key or key.endswith("/close") else .21))
    y = round(h*.11)
    mask = Image.new("L", face.size)
    draw = ImageDraw.Draw(mask)
    draw.rectangle((border, border, w-1-border, h-1-border), fill=255)
    draw.rectangle((x, y, w-1-x, h-1-y), fill=0)
    # Safeguard the brighter bevels and colored glyph pixels beyond the center.
    r, g, b, _ = face.split()
    dark = ImageChops.lighter(r, ImageChops.lighter(g, b)).point([255]*72+[0]*184)
    return ImageChops.darker(mask, dark)


def transparent_light(layer, state, bank):
    """Hover widgets draw above native text, so keep their centers transparent."""
    from finish_r6 import effect, tab
    w, h = layer.size
    zero = Image.new("RGBA", layer.size, (0, 0, 0, 255))
    glow = effect(zero, state)
    overlay = Image.new("RGBA", layer.size, (254, 153, 68, 0))
    power = glow.getchannel("R").point([max(0, a-7) for a in range(256)])
    if bank:
        # Replace the old braided hover outline. Never paint a second rim.
        layer = tab(layer.size, "hover")
        alpha = Image.new("L", layer.size)
        ImageDraw.Draw(alpha).rectangle((0, 0, w-1, h-1), outline=255, width=2 if h >= 44 else 1)
        layer.putalpha(alpha)
    # Keep the center free for native labels, search caret and map icons.
    # Taper each branch over its final 12% of the control width. A hard
    # rectangular cutoff would clip the visible tips on the longer fields.
    ramp = Image.new("L", (w, 1))
    ramp.putdata([round(255*min(1., max(0., (.26-min(x, w-1-x)/w)/.12))) for x in range(w)])
    power = ImageChops.multiply(power, ramp.resize((w, h)))
    overlay.putalpha(power)
    return Image.alpha_composite(overlay, layer)


def render(key, role, state, original, padding, index, blank=None):
    from finish_r6 import effect, tab
    if role in ("secondary", "bank", "symbol"):
        w, h = original.size
        plate = tab((w, h-padding), state, thin=role != "bank")
        if key == VENDOR and index >= 2:
            plate = Image.blend(plate, Image.new("RGBA", plate.size, (130, 9, 3, 255)), .48)
        frame = Image.new("RGBA", original.size)
        frame.paste(plate)
        if role == "symbol":
            # Both old and new templates are matched by state and by quality.
            frame.paste(original, mask=symbol_mask(original, blank))
        return frame
    if role in ("action", "mode"):
        if state == "unused":
            return original
        return effect(original, state, effect_mask(original, key))
    assert role in ("selection", "overlay", "field")
    return transparent_light(original, state, role == "overlay")


def find_base(before, out):
    for root in (Path.cwd(), *before.resolve().parents, *out.resolve().parents):
        candidate = root/"scratch/20261216-lightning-ui/thin-manifest.json"
        if candidate.is_file():
            return candidate
    raise FileNotFoundError("Supply --base with the pinned Thin source manifest.")


def write_json(target, doc):
    target.parent.mkdir(exist_ok=True, parents=True)
    target.write_bytes((json.dumps(doc, indent=2)+"\n").encode())


def generate(before, out, base_file):
    if before.resolve() == out.resolve():
        raise ValueError("Choose a separate output directory.")
    manifest = json.loads((before/MANIFEST).read_bytes())
    base = json.loads(base_file.read_bytes())
    patch = manifest["inputs"]
    assert len(patch) == 3126 and len(base["inputs"]) == 3291
    assert base["ref"] == manifest["ref"]
    assert BASE == base["sha256"] == manifest["base_sha256"] == signature(base["inputs"])
    assert PREVIOUS == manifest["sha256"] == signature(base["inputs"] | patch)
    changes = {}
    for key, role, states, reserve in recipes():
        for ext in (HD, LOW):
            rel = path(key, ext)
            name = rel.as_posix()
            assert name not in changes
            raw = (before/rel).read_bytes()
            atlas, frames = read(raw)
            if key == "compendium/grail_base0":
                # Reuse the Sets All star at its original size in every state.
                # Keep the target header, addressing and native button binding.
                star = (before/path(UNIFIED+"set_all", ext)).read_bytes()
                assert star[:HEADER.size] == raw[:HEADER.size]
                frames = read(star)[1]
            assert len(frames) == len(states), (key, len(frames), states)
            padding = reserve if ext == HD else reserve//2
            blank = read((before/path(CATEGORY, ext)).read_bytes())[1] if role == "symbol" else None
            for i, (state, native) in enumerate(zip(states, frames, strict=True)):
                frame = render(key, role, state, native, padding, i, blank[i] if blank else None)
                assert frame.size == native.size
                atlas.paste(frame, (i*frame.width, 0))
            # Preserve the entire original header and unused trailing atlas columns.
            compiled = raw[:HEADER.size] + atlas.tobytes()
            changes[name] = {"profile": role, "states": list(states), "before": sha(raw),
                             "sha256": sha(compiled), "header": sha(raw[:HEADER.size])}
            assert raw != compiled, name
            if is_thin(key):
                record = patch[MPQ+key+ext]
                assert record == {"path": name, "sha256": sha(raw)}
                record["sha256"] = sha(compiled)
            target = out/rel
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(compiled)
    merged = base["inputs"] | patch
    assert len(merged) == 3293
    manifest["sha256"] = signature(merged)
    write_json(out/MANIFEST, manifest)
    ledger = {
        "scope": ["IT-02", "IT-03", "IT-04", "IT-05", "CTL-01", "CTL-03"],
        "before_thin_sha256": PREVIOUS, "thin_sha256": manifest["sha256"],
        "manifest_sha256": sha((out/MANIFEST).read_bytes()),
        "bindings": {
            "BankTabs": "Native desktop and controller 0 inactive, 1 active. Preserve the native padding below the face and clear the entire jewel extension.",
            "VendorPanel": "Desktop Armor, Weapons, Weapons and Misc share Stash_Tabs 0 inactive, 1 active. The two red variants remain red. The controller uses separate VendorTabs.",
            "Compendium": "Both bank layouts share 0 normal, 1 hover, 2 press, 3 disabled and separate frame 4 selection. Hover on the five storage tabs uses transparent TabHover5 through TabHover9.",
            "Category": "Use extra-thin C for the linked Grail item categories, four Set selectors and five Map tiers. Use the Sets All gold star for the first Grail category. Preserve all other per-state symbols.",
            "MapTier": "Thin On uses 4 for idle and hover, 2 for press and 3 for disabled. Both standalone banks use 2 for selected and pressed.",
            "Filters": "The two filter-hit proxies stay transparent. Each mode has its own visible normal, hover/focus and down images. Modes 1 and 2 are active filters.",
            "Inputs": "MeterHover and SearchHover keep the existing transparent centers. The native map selection overlay sits below the item icon.",
            "Actions": "The fifth spare frame of each momentary action remains unused. Convert has normal, pressed and hover in that order.",
        },
        "preserved": ["Bank layouts, button rectangles, actions and hit regions", "Discovery sockets, item and rune artwork",
                      "Map affinity, invalid and valid placement colors", "Header, Maps flanks, footer and card artwork"],
        "outputs": changes,
    }
    write_json(out/LEDGER, ledger)
    print(f"{len(changes)} updated stash control atlases. Thin merged SHA-256 {manifest['sha256']}")


def previews(before, out, proof):
    """Read final sprite bytes. Text and item overlays are supplied by the game."""
    proof.mkdir(exist_ok=True, parents=True)

    def frames(key, ext=HD):
        rel = path(key, ext)
        return read((out/rel if (out/rel).is_file() else before/rel).read_bytes())[1]

    def sample(key, state=0, ext=HD):
        return frames(key, ext)[state]

    for ext, scale, suffix in ((HD, 1, ""), (LOW, 2, "-lowend")):
        field = sample(UNIFIED+"backing", 0, ext)

        def panel(active, top, height):
            region = field.crop((0, 0, field.width, height//scale))
            for index in range(8):
                x = (462+276*index if index < 3 else 186+276*(index-3))//scale
                y = (50 if index < 3 else 114)//scale
                region.alpha_composite(sample(UNIFIED+"tabs", 4 if active == index else 0, ext), (x, y))
            if active == 0:
                for i in range(24):
                    icon = sample("compendium/grail_base"+str(i), 4 if i == 0 else 0, ext)
                    region.alpha_composite(icon, ((186+115*(i%12))//scale, (192+77*(i//12))//scale))
            elif active == 1:
                for i, name in enumerate(SETS):
                    icon = sample(UNIFIED+"set_"+name, 4 if i == 1 else 0, ext)
                    region.alpha_composite(icon, ((645+116*i)//scale, 211//scale))
                plaque = read((before/OVERLAY/(MPQ+"panel/pd2rx/collection/sets/plaque"+ext)).read_bytes())[0]
                region.alpha_composite(plaque, (562//scale, 288//scale))
            elif active == 7:
                for i in range(5):
                    icon = sample(UNIFIED+"maptier", 4 if i == 2 else 0, ext)
                    region.alpha_composite(icon, ((638+96*i)//scale, 179//scale))
            return region.crop((118//scale, top//scale, 1634//scale, height//scale))

        strips = [panel(0, 32, 364), panel(1, 32, 386), panel(7, 32, 260)]
        sheet = Image.new("RGB", (strips[0].width, sum(im.height for im in strips)+12), (66, 52, 41))
        y = 0
        for im in strips:
            sheet.paste(im, (0, y))
            y += im.height+6
        sheet.save(proof/("stash-selectors"+suffix+".png"))

    def contact(name, rows):
        cells = [(label, [im for key in keys for im in frames(key)]) for label, keys in rows]
        w = max(sum(im.width for im in line) for _, line in cells)
        h = sum(32+max(im.height for im in line) for _, line in cells)
        pic = Image.new("RGB", (w+24, h+12), (29, 27, 26))
        draw = ImageDraw.Draw(pic)
        y = 4
        for label, line in cells:
            draw.text((12, y+2), label, fill=(229, 203, 158))
            x = 12
            for im in line:
                pic.paste(im, (x, y+22), im)
                x += im.width
            y += 32+max(im.height for im in line)
        pic.save(proof/(name+".png"))

    contact("stash-native", [
        ("Mouse bank    /    normal, selected", ["panel/stash/mkb_tabs_195_tga"]),
        ("Controller bank    /    normal, selected", [PAD+"additionalstash/ctrl_tabs_215_tga"]),
        ("Controller four-frame atlas", [PAD+"stashtabs"]),
        ("Desktop vendor    /    Armor, Weapons, Misc    /    normal, selected and warning variants", [VENDOR]),
        ("Maps    /    normal, hover, selected    /    separate base selection", ["panel/pd2r/stash_tier_button", "panel/pd2r/stash_base_select"]),
        ("Shared page buttons    /    normal, hover, pressed, disabled", ["panel/stash/stash_leftarrow", "panel/stash/stash_rightarrow"]),
    ])
    contact("stash-states", [
        ("Collection tabs    /    normal, hover, pressed, disabled, selected", [UNIFIED+"tabs"]),
        ("Map tiers    /    normal, hover, pressed, disabled, selected", [UNIFIED+"maptier"]),
        ("Set symbols    /    All, Common", [UNIFIED+"set_all", UNIFIED+"set_common"]),
        ("Set symbols    /    Uncommon, Class", [UNIFIED+"set_uncommon", UNIFIED+"set_class"]),
        ("Ownership    /    all, include, exclude    /    each mode has idle, hover or focus, and pressed", [UNIFIED+"filter-modes"]),
        ("Discovery    /    all, include, exclude", [UNIFIED+"ruby-modes"]),
        ("Cube    /    normal, pressed, hover", [UNIFIED+"transmutebutton-stash"]),
        ("Hover overlays    /    bank tab, search, progress", [UNIFIED+"tabs_edge", UNIFIED+"search_edge", UNIFIED+"meter_edge"]),
    ])


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--before", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--base", type=Path)
    parser.add_argument("--proof", type=Path)
    cli = parser.parse_args()
    generate(cli.before, cli.out, cli.base or find_base(cli.before, cli.out))
    if cli.proof:
        previews(cli.before, cli.out, cli.proof)
