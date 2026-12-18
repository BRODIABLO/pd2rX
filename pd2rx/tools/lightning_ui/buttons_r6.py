"""Compile Pass 6 controls over a verified Pass 3 worktree snapshot.

Set LIGHTNING_R6 to the expanded donor pack and use
python -B buttons_r6.py --before <pass3> --out <stage> --proof <proofs>.
Only changed atlases are written. The receipt also covers unchanged resources.
"""
import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import struct

import numpy as np
from PIL import Image, ImageDraw

from finish_r6 import tab, effect
from verify_options import jsonc, widgets


UI = Path("files/data/hd/global/ui")
LAYOUT = Path("files/data/global/ui/layouts")
PREVIOUS = Path("pd2rx/docs/lightning-ui/pass3/buttons.json")
RECEIPT = Path("pd2rx/docs/lightning-ui/pass6/buttons.json")
SET = "panel/pd2rx/lightning/settings/"
TAB = SET+"tabs"
CHR = "panel/chronicle/"
QUALITY = (("hd", ".sprite"), ("lowend", ".lowend.sprite"))
STATES = {
    "N": "normal", "S": "selected", "D": "disabled", "F": "focus",
    "P": "pressed", "H": "hover", "SH": "selected_hover", "SP": "selected_pressed",
    "-": "unused",
}

# The native tabs have transparent skirts for the former selection diamond.
# Fit inside the existing opaque face and the smaller of the shared tab steps.
# Tuples are HD pixel rectangles. Keep the sheet, target and caption anchors.
FACES = {
    "frontend/hd/final/frontend_tabs": (1, 0, 331, 69),
    TAB: (1, 0, 267, 108),
    CHR+"chronicle_tabs": (3, 0, 269, 107),
    CHR+"slot_list_small": (0, 0, 358, 94),
    CHR+"slot_list_medium": (0, 0, 454, 94),
    CHR+"slot_list_small_golddeco": (0, 0, 358, 94),
    "panel/pd2rx/lightning/cosmetics_tab": (0, 0, 300, 60),
    "controller/panel/vendor/v2/vendortabs": (0, 0, 269, 107),
}
THIN = {"controller/panel/vendor/v2/vendortabs"}
EXTRA = {
    "ProjectMenu/CompendiumFocus": ("S", "characterselectpanelhd.json CharacterList/Selection"),
    "panel/pd2rx/lightning/roster_create_focus": ("F", "controller/characterselectpanelhd.json CreateCharacter"),
    "controller/hoverimages/controller_vram_hover": ("F", "videooptionspanelhd.json VRAMUsage focus only"),
}


def owned(key):
    if key.startswith(("panel/waypoints/", "controller/panel/waypoints/")):
        return False
    return "questlogtab" not in key and key not in {
        "panel/pd2rx/lightning/dialogue_red", "controller/hoverimages/questtab_hover",
        "controller/hoverimages/classicquesttab_hover", "controller/hoverimages/waypointitem_hover",
    }


def specifications(before):
    """The P3 ledger contains exact witnesses for CASC and implicit aliases."""
    earlier = json.loads((before/PREVIOUS).read_bytes())["controls"]
    for key, row in earlier.items():
        if not owned(key):
            continue
        states = [STATES[s] for s in row["order"]]
        # Slot_Reward is an item preview/pick. Its selected overlay is also
        # used for pressed/hovered states. Do not turn this card into a tab.
        kind = "card" if key == CHR+"slot_reward" else row["kind"]
        if kind in ("tab", "decorated"):
            assert key in FACES, key
        yield key, kind, states, row
    for key, (code, binding) in EXTRA.items():
        assert key not in earlier
        yield key, "focus" if code == "F" else "selection", [STATES[code]], {"bindings": [binding]}


def unpack(raw):
    magic, v, fw, width, h, _, count, *_ = struct.unpack_from("<4sHH8I", raw)
    assert magic in (b"SpA1", b"SPa1") and v == 31 and 0 < fw*count <= width
    assert len(raw) == 40+width*h*4
    return fw, count, Image.frombytes("RGBA", (width, h), raw[40:])


def rect(sheet, fw, n, i):
    x = round((sheet.width-fw)*i/max(1, n-1))
    return x, 0, x+fw, sheet.height


def scale(box, src, dest):
    return tuple(round(value*dest[i % 2]/src[i % 2]) for i, value in enumerate(box))


def navigation(key, source, state, i, hd):
    """Replace the old tab completely, including any socket, halo and gutters."""
    base = FACES[key]
    area = base if hd is None else scale(base, hd.size, source.size)
    result = Image.new("RGBA", source.size)
    size = area[2]-area[0], area[3]-area[1]
    if hd is None:
        # Options references slots 0 and 1 only. Its historical second art pair
        # also needs its jewel removed, without introducing a new layout state.
        style = ("selected_hover", "hover")[i-2] if key == TAB and i >= 2 else state
        skin = tab(size, style, thin=key in THIN)
        if key == CHR+"slot_list_small_golddeco":
            # The parent category's left-side gold icon distinguishes it from
            # its child rows. Isolate the inlay, excluding all old braided trim.
            region = (7, 10, 29, source.height-10)
            art = source.crop(region)
            mask = art.convert("L").point(lambda p: min(255, max(0, (p-55)*7)))
            skin.paste(art, region, mask)
    else:
        skin = hd.crop(base).resize(size, Image.Resampling.LANCZOS)
    result.paste(skin, area)
    return result


def surface(key, kind, tile, state):
    """Protect raised symbols, live-state colours, highlights and surrounding shadows."""
    if state in ("unused", "normal", "disabled"):
        return tile
    if kind == "focus":
        # Bright focus masks have no charcoal face. They stay independent of
        # any activation beneath them and retain their native luminous silhouette.
        return tile
    dropdown = key.startswith("panel/dropdown")
    if dropdown and key.endswith("_center"):
        # The renderer repeats this narrow slice to fill the gap. Repeating a
        # cinder branch here would create a regular comb across the live text.
        return tile
    w, h = tile.size
    rim = round(min(w, h)*(.06 if kind in ("action", "card", "check") else .11))
    # Some sheets include a deep drop shadow. Fit the fissures to the
    # recessed face rather than deriving an inset from the full sprite.
    bounds = (rim, rim, w-rim, h-rim)
    if key.endswith(("/closebtn_4x", "/exit_red", "/settings/close")):
        bounds = scale((21, 12, 62, 53), (83, 84), tile.size)
    elif key.endswith("levelupbutton") and "lightning" in key:
        bounds = scale((18, 21, 66, 62), (83, 84), tile.size)
    elif key == CHR+"btn_collapse":
        bounds = scale((26, 24, 68, 69), (94, 94), tile.size)
    elif key.startswith("panel/party/") and key != "panel/party/eyebtn" and kind == "glyph":
        bounds = scale((16, 14, 59, 56), (75, 75), tile.size)
    elif key == "panel/trade/acceptbutton":
        bounds = scale((17, 15, 58, 56), (75, 75), tile.size)
    elif key == "panel/pd2r/inventory_lock":
        bounds = scale((16, 18, 80, 77), (96, 96), tile.size)
    elif key == "ProjectMenu/NavGold":
        bounds = scale((110, 14, 362, 44), (472, 60), tile.size)
    elif key.endswith("/advance"):
        bounds = scale((11, 14, 36, 45), (50, 68), tile.size)
    source = tile.crop(bounds)
    r, g, b, a = np.asarray(source).astype(np.float32).transpose(2, 0, 1)
    weight = np.clip((150-r)/90, 0, 1)
    # Ticks, signal colours, attack warnings and red alert banks retain their
    # native meaning. A pressed or hovered glyph cannot bleed onto the shadow.
    semantic = (r > 2*g+20) | (b > r+16) | (g > r+12)
    if kind == "check":
        weight[r > 115] = 0
    if key == "ProjectMenu/NavGold":
        # The ribbon is a translucent, short line over the original panel.
        weight = np.ones_like(r)
    if key.endswith("/advance"):
        y, x = np.ogrid[:source.height, :source.width]
        weight[(abs(2*y/source.height-1)+x/source.width) > 1] = 0
    if kind == "glyph" and key != "ProjectMenu/NavGold":
        weight *= np.clip((a-130)/80, 0, 1)
    if dropdown:
        # Clip before the cap/tile seam, without touching the blue indicator.
        xx = np.arange(source.width)
        mask = np.clip((.62-xx/source.width)*8, 0, 1)
        weight *= mask if key.endswith("_left") else mask[::-1]
    weight[semantic] = 0
    mask = Image.fromarray(np.rint(weight*255).astype("uint8"))
    result = tile.copy()
    result.paste(effect(source, state, mask=mask), bounds)
    return result


def sha(raw):
    return sha256(raw).hexdigest()


def compose(key, kind, states, raw, hd=None):
    fw, count, original = unpack(raw)
    assert len(states) == count
    is_tab = key in FACES
    sheet = Image.new("RGBA", original.size) if is_tab else original.copy()
    tiles, changed = [], []
    for i, state in enumerate(states):
        cell = rect(original, fw, count, i)
        tile = original.crop(cell)
        if is_tab:
            art = navigation(key, tile, state, i, hd[i] if hd is not None else None)
        else:
            art = surface(key, kind, tile, state)
        if tile.tobytes() != art.tobytes():
            changed.append(i)
        sheet.paste(art, cell)
        tiles.append(art)
    cooked = raw[:40]+sheet.tobytes()
    if not is_tab:
        assert raw[43::4] == cooked[43::4], key
    receipt = dict(before=sha(raw), after=sha(cooked), size=tiles[0].size, changed=changed,
                   header=raw[:40].hex(), alpha=sha(cooked[43::4]))
    if is_tab:
        receipt["face"] = FACES[key] if hd is None else scale(FACES[key], hd[0].size, tiles[0].size)
    return cooked, receipt, tiles


def options(before):
    """Audit dropdown, carousel, checkbox and slider owners beyond the tab bar."""
    profile = jsonc(before/LAYOUT/"_profilehd.json")
    files = ["settingspanel", "controller/settingspanel", "videooptionspanel", "soundoptionspanel",
             "gameplayoptionspanel", "keybindingmenu", "colorblindcalibrationpanel",
             "screenspacecalibrationpanel", "aa-settings-host/lootfilter"]
    kinds = ("SettingsSliderWidget", "CarouselWidget", "DropdownListWidget", "ToggleButtonWidget",
             "ScrollControllerWidget", "ButtonWidget")
    counts = {}
    for owner in files:
        counter = Counter()
        for w in widgets(jsonc(before/LAYOUT/(owner+"hd.json"))):
            name = w.get("type")
            if name not in kinds:
                continue
            f = w["fields"]
            if isinstance(f, str):
                f = profile[f[1:]]
            counter[name] += 1
            if name == "SettingsSliderWidget":
                assert f["indicatorFilepath"].lower().replace("\\", "/") == "pausemenu/horizontalindicator"
            if name == "ToggleButtonWidget":
                assert f["filename"] == SET+"check"
        counts[owner] = dict(counter)
    return counts


def overview(rows, proof, name, columns, cw, rh):
    sheet = Image.new("RGB", (columns*cw, ((len(rows)+columns-1)//columns)*rh), "#211f1e")
    draw = ImageDraw.Draw(sheet)
    for i, (key, states, frames) in enumerate(rows):
        x = (i % columns)*cw+6
        y = (i//columns)*rh+6
        draw.text((x, y), key+"    "+" | ".join(states), fill="#e0d5ba")
        for tile in frames:
            cell = tile.copy()
            cell.thumbnail(((cw-16)//len(frames)-2, rh-30), Image.Resampling.LANCZOS)
            sheet.paste(cell, (x, y+16), cell)
            x += cell.width+2
    sheet.save(proof/(name+".png"))


def run(before, out, proof):
    assert before.resolve() != out.resolve()
    assert not (before/RECEIPT).exists(), "Use the pre-Pass-6 snapshot to avoid adding heat twice"
    report = {
        "source": PREVIOUS.as_posix(), "source_sha256": sha((before/PREVIOUS).read_bytes()),
        "options": options(before),
        "controls": {},
        "notes": [
            "Native bindings use the referenced Pass 3 state ledger. All inherited indices and focus offsets are unchanged.",
            "All tab faces replace the old skirt and any jewel. Options cells 2 and 3 are unbound backups of the highlighted pair.",
            "Checked marks, alert colours, disabled art and independent keyboard/controller focus masks retain native coverage.",
            "Single-state slider tracks, scroll thumbs, text fields, VRAM fills and calibration references have no pressed state.",
            "Repeated dropdown centers keep their original fill. The two end caps carry the transient fissures.",
            "Unbound confirmation art and fully transparent QuickPlay frames stay untouched. No new control events are introduced.",
            "Other passes own the shared desktop vendor sheet, stash, swaps, skills, quests and waypoint controls.",
            "Offline art and binding checks only. Runtime ownership of generated widgets and physical input are untested.",
        ],
    }
    rows = []
    for key, kind, states, prior in specifications(before):
        entry = report["controls"][key] = dict(kind=kind, order=states)
        if key in EXTRA:
            entry["bindings"] = prior["bindings"]
        if key in FACES:
            entry["frame"] = "thin C" if key in THIN else "C"
        hd = None
        for label, ext in QUALITY:
            path = UI/(key+ext)
            raw = (before/path).read_bytes()
            if label in prior:
                assert sha(raw) == prior[label]["after"], f"Pass 3 input mismatch for {path}"
            cooked, entry[label], frames = compose(key, kind, states, raw, hd)
            if cooked != raw:
                (out/path).parent.mkdir(parents=True, exist_ok=True)
                (out/path).write_bytes(cooked)
            if hd is None:
                hd = frames
                if proof:
                    rows.append((key, states, frames))
    receipt = out/RECEIPT
    receipt.parent.mkdir(parents=True, exist_ok=True)
    receipt.write_bytes((json.dumps(report, indent=2)+"\n").encode())
    if proof:
        proof.mkdir(parents=True, exist_ok=True)
        overview([row for row in rows if row[0] in FACES], proof, "navigation", 1, 1160, 152)
        overview([row for row in rows if row[0].startswith(SET)], proof, "options", 1, 1320, 152)
        for i in range(0, len(rows), 18):
            overview(rows[i:i+18], proof, f"controls-{i//18+1}", 2, 744, 125)
    controls = report["controls"]
    changed = sum(bool(r[q]["changed"]) for r in controls.values() for q, _ in QUALITY)
    print(f"Pass 6 button audit covers {len(controls)} pairs, {changed} changed files, {len(FACES)} navigation sheets")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--proof", type=Path)
    run(**vars(parser.parse_args()))

