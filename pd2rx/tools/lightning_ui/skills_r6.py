"""Pass 6. Build from Pass 3 plus the donors under LIGHTNING_R6.

Only PNG proofs use the optionally supplied Exocet font. No drawn labels ship.
"""
import argparse
from functools import lru_cache
from hashlib import sha256
import json
import os
from pathlib import Path
import struct

import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

from finish_r6 import effect, tab

PACK = Path(os.environ["LIGHTNING_R6"])
# Use the exact same charcoal registration as the accepted quest compositor.
os.environ["LIGHTNING_R2"] = str(PACK)
from r2 import stone

UI = Path("files/data/hd/global/ui")
LAY = Path("files/data/global/ui/layouts")
REPORT = Path("pd2rx/docs/lightning-ui/pass6/skills.json")
LOCAL = "panel/pd2rx/lightning/"
SPELLS = ("spells/skill_trees/", "controller/panel/spells/v2/")
QLOG = (LOCAL+"quest_red", LOCAL+"pad_questlog_v2_questlogbg")
COVER = (LOCAL+"quest_log_qlpanelcover", LOCAL+"pad_questlog_v2_questlog_panelcover")
BASE = (LOCAL+"skill_frame", SPELLS[1]+"centerpanelbg_skilltrees")
NAV = ("panel/waypoints/waypoints_base", "controller/panel/waypoints/v2/waypointsbg")
QUEST_TABS = (LOCAL+"quest_log_questlogtab", LOCAL+"pad_questlog_v2_questlogtab")
WAY_TABS = ("panel/waypoints/waypoints_tab", "controller/panel/waypoints/v2/waypointstab")
HOVER = "controller/hoverimages/"
SUFFIX = (".sprite", ".lowend.sprite")
HEADER = struct.Struct("<4sHH8I")
R = Image.Resampling.LANCZOS
ACTIONS = ("normal", "pressed", "disabled", "hover")
ROWS = {
    "panel/waypoints/waypoints_button": ("normal", "hover", "pressed"),
    "panel/waypoints/waypoints_button_active": ("selected", "selected_hover", "selected_pressed"),
    "panel/waypoints/waypoints_button_disabled": ("disabled", "disabled"),
    "controller/panel/waypoints/v2/waypointselectable": ("normal", "hover"),
    "controller/panel/waypoints/v2/waypointcurrent": ("selected",),
    "controller/panel/waypoints/v2/waypointunselectable": ("disabled",),
}
DONORS = {
    "quest/source/compendium-narrative-frame-donor.png":
        "7a11aee9e9e045fb871f533d5dfdbe13174d3077031725425abb44cdf5cd0ba0",
    "quest/source/compendium-fine-divider-donor.png":
        "448c569d90a14f4547d1dce04f996c13f7bb52d804fce5dd409e6554d114ef70",
    "warlock-chaos/donors/warlock-chaos-underlay-original.png":
        "e4df554c72ce4b891e94afb4f10a3473065ac911e0f9889a9ba7ad2700e23f6e",
    "warlock-chaos/donors/warlock-chaos-underlay-normalized.png":
        "aa9061f3587dc07bba36308798e52c137d7141fab52c15b378064fafce010cad",
    "warlock-chaos/donors/warlock-chaos-engraving-mask.png":
        "14ad86194e1b5afe150cffa2ec600eb78a82329d63e2c37c1d52ae3bb11f6187",
}


def digest(data):
    return sha256(data).hexdigest()


def donor(name):
    path = PACK/"audit/donors"/name
    if digest(path.read_bytes()) != DONORS[name]:
        raise ValueError(path)
    return Image.open(path).convert("RGBA")


def save(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def decode(data):
    h = HEADER.unpack_from(data)
    assert h[:2] == (b"SpA1", 31) and len(data) == HEADER.size + 4*h[3]*h[4]
    assert h[-2:] in ((0, 0), (len(data)-HEADER.size, 4))
    return h, Image.frombytes("RGBA", h[3:5], data[HEADER.size:])


def interval(head, index):
    # The two-pixel inter-frame stride on class pages is independent of
    # quality. Act atlases and waypoints have zero or one spare pixel.
    width, atlas_width, count = head[2], head[3], head[6]
    if count == 3 and atlas_width == 3*(width+2):
        x = (width+2)*index
    else:
        x = round((atlas_width-width)*index/max(count-1, 1))
    return x, 0, x+width, head[4]


def nine_slice(src, target):
    # The recovered Compendium source uses 40px corners, including its
    # antialiasing. Leave the entire center transparent.
    out = Image.new("RGBA", target)
    for row in range(3):
        for col in range(3):
            if row == col == 1:
                continue
            def region(w, h):
                xx, yy = [0, 40, w-40, w], [0, 40, h-40, h]
                return xx[col], yy[row], xx[col+1], yy[row+1]
            x, y, r, b = region(*target)
            out.paste(src.crop(region(*src.size)).resize((r-x, b-y), R), (x, y))
    out.putalpha(out.getchannel("A").point(lambda a: round(a*.82)))
    return out


def narrative(art, controller):
    # Preserve the exact art outside the previous story frame. For pad the
    # text union in the inherited parent is (175,850)..(1622,1370). Background
    # x=18 and corners consume part of the lateral space. The divider is in
    # the 55px gap between the title and body. Leave both live text boxes clear.
    box = (149, 826, 1649, 1386) if controller else (175, 801, 948, 1368)
    x, y, right, bottom = box
    width, height = right-x, bottom-y
    clear = (x, y, right, 1394 if controller else bottom)
    field = stone(art.size)
    # Guard against mismatched material phase or an unrelated source tree.
    assert art.crop((400, 1060, 700, 1300)).tobytes() == field.crop((400, 1060, 700, 1300)).tobytes()
    art.paste(field.crop(clear), clear[:2])
    border = nine_slice(donor("quest/source/compendium-narrative-frame-donor.png"), (width, height))
    art.alpha_composite(border, (x, y))
    original = donor("quest/source/compendium-fine-divider-donor.png")
    dx = (original.width-(width-60))//2
    line = original.crop((dx, 0, dx+width-60, original.height))
    line.putalpha(line.getchannel("A").point(lambda a: round(a*.56)))
    mid = 964 if controller else 922
    art.alpha_composite(line, (x+30, mid-line.height//2))
    return art


@lru_cache(maxsize=2)
def curl(low):
    # The R2 lower-right quadrant began at source x=512. The actual arc
    # starts at x~270. Register a 768px-wide piece so x=512 still lands on
    # exactly the existing column. Reuse the accepted calibrated stroke mask.
    original = donor("warlock-chaos/donors/warlock-chaos-underlay-original.png")
    art = donor("warlock-chaos/donors/warlock-chaos-underlay-normalized.png")
    mask = donor("warlock-chaos/donors/warlock-chaos-engraving-mask.png").convert("L")
    assert original.size == mask.size == art.size == (1024, 1536)
    alpha = np.array(mask)
    near = Image.fromarray((alpha >= 220).astype("uint8")).filter(ImageFilter.MaxFilter(9))
    alpha[(alpha < 90) | (np.asarray(near) == 0)] = 0
    art.putalpha(Image.fromarray(alpha))
    full = art.crop((256, 768, 1024, 1536)).resize((564, 564), R)
    if low:
        full = full.resize((282, 282), R)
    # The right two thirds already ship, including native rank/graph pixels.
    # Supply only the continuous missing left third, never a stone rectangle.
    addition = full.crop((0, 0, full.width//3, full.height))
    assert addition.getbbox()[0] > 0 and addition.getbbox()[1] > 3*addition.height//4
    return addition


def recover_chaos(tile, low):
    piece = curl(low)
    scale = 2 if low else 1
    x = tile.width - 19//scale - 3*piece.width
    y = tile.height - 17//scale - piece.height
    box = (x, y, x+piece.width, y+piece.height)
    old = tile.crop(box)
    # A graph update that occupies this region needs a new layer audit.
    assert not np.any((np.asarray(old)[:, :, 3] > 0) & (np.asarray(piece)[:, :, 3] > 0))
    tile.alpha_composite(piece, (x, y))


@lru_cache(maxsize=12)
def skill_strip(controller, low, index, extra):
    width, height = (1756, 126) if extra else ((1793, 130) if controller else (1162, 270))
    strip = Image.new("RGBA", (width, height))
    for k in range(4 if controller else 3):
        x, y, w, h = (269+314*k, 17, 313, 96) if controller else (136+297*k, 161, 294, 89)
        if extra:
            x, y = x-19, y-4
        strip.paste(tab((w, h), "selected" if k == index else "normal"), (x, y))
    return strip.resize((width//2, height//2), R) if low else strip


def act_stem(quest, controller, classic):
    key = (QUEST_TABS if quest else WAY_TABS)[controller]
    return key + (("_classic" if quest or controller else "_original") if classic else "")


def act_cell(high_size, quest, controller, state):
    # Limit the face to the existing live strip. The source's trailing
    # overhang belonged to the tab jewel. The first waypoint row begins
    # 63px after the desktop tab origin and 112px after the pad origin.
    w, h = high_size
    top, end = ((14, 108) if quest else (8, 108)) if controller else (0, 70 if quest else 63)
    art = Image.new("RGBA", (w, h))
    art.paste(tab((w-4, end-top), state), (2, top))
    return art


def row_face(tile, state, low, controller):
    if state in ("normal", "disabled"):
        return tile
    # These are translucent rows over a common field. Only the isolated
    # fissures add coverage. Preserve all existing stamp, halo and rail bytes.
    s = 2 if low else 1
    box = ((172 if controller else 166)//s, 4//s, tile.width-5//s, tile.height-7//s)
    face = tile.crop(box)
    black = Image.new("RGBA", face.size, (0, 0, 0, 255))
    light = np.array(effect(black, state))[:, :, :3]
    light -= light.min(axis=(0, 1))
    # These rows have no separate enclosing bevel. Fade the two hot edges
    # into the stone instead of ending them abruptly above the divider.
    y, x = np.ogrid[:face.height, :face.width]
    ends = abs(x-face.width/2)/face.height
    fade = np.clip((ends-(face.width/2/face.height-1.87))/.4, 0, 1)
    fade = fade*np.clip((face.height-y)/(.10*face.height), 0, 1)
    light = np.rint(light*fade[:, :, None]*.72).astype("uint8")
    a = light.max(axis=2)
    rgb = np.rint(light*255.0/np.maximum(a, 1)[:, :, None]).clip(0, 255)
    layer = Image.fromarray(np.dstack([rgb, a]).astype("uint8"))
    face.alpha_composite(layer)
    tile.paste(face, box[:2])
    return tile


def focus(tile):
    # Preserve the exact independent indicator outline. This is also the
    # skill branch and General Skills focus mask on controller.
    ink = Image.new("RGBA", tile.size, (222, 178, 104))
    ink.putalpha(tile.getchannel("A"))
    out = effect(ink, "focus", mask=Image.new("L", ink.size, 255))
    assert out.getchannel("A").tobytes() == tile.getchannel("A").tobytes()
    return out


class Build:
    def __init__(self, args):
        self.before, self.out = args.before, args.out
        self.proof, self.font = args.proof, args.font
        assert self.before.resolve() != self.out.resolve()
        self.files = {}
        if self.proof:
            self.proof.mkdir(parents=True, exist_ok=True)

    def read(self, key, low):
        path = UI/(key+SUFFIX[low])
        target = self.out/path
        return decode((target if target.exists() else self.before/path).read_bytes())

    def write(self, path, before, data, info):
        self.files[path.as_posix()] = dict(source=digest(before), sha256=digest(data),
                                           changed=data != before, **info)
        if data != before:
            save(self.out/path, data)

    def sheet(self, key, low, process, states):
        path = UI/(key+SUFFIX[low])
        before = (self.before/path).read_bytes()
        head, image = decode(before)
        assert len(states) == head[6], key
        for index, state in enumerate(states):
            box = interval(head, index)
            tile = process(image.crop(box), index, state)
            assert tile.size == (head[2], head[4]) and tile.mode == "RGBA"
            image.paste(tile, box[:2])
        data = before[:HEADER.size]+image.tobytes()
        self.write(path, before, data, dict(header=list(head[1:]), states=states))

    def skills(self):
        for controller, folder in enumerate(SPELLS):
            for low in (0, 1):
                for hero in ("am", "as", "ba", "dr", "ne", "pa", "so", "wa"):
                    def branch(tile, idx, state):
                        strip = skill_strip(controller, low, idx, False)
                        assert tile.width == strip.width
                        tile.paste(strip)
                        if hero == "wa" and idx == 0:
                            recover_chaos(tile, low)
                        return tile
                    self.sheet(folder+hero+"skilltree", low, branch, ("tab0", "tab1", "tab2"))
                if controller:
                    def general(tile, idx, state):
                        tile.paste(skill_strip(True, low, 3, True))
                        return tile
                    self.sheet(folder+"skilltreeextra", low, general, ("general",))

    def quests(self):
        path = LAY/"controller/questlogpaneloriginalhd.json"
        old = (self.before/path).read_bytes()
        source = b'"x": 180, "y": 1020, "width": 1442, "height": 378'
        assert old.count(source) == 1
        self.write(path, old, old.replace(source, source.replace(b"1020", b"992")),
                   dict(widget="LongDescription", y_before=1020, y_after=992))
        for controller, key in enumerate(QLOG):
            full = narrative(decode((self.before/UI/(key+".sprite")).read_bytes())[1], controller)
            for low in (0, 1):
                self.sheet(key, low, lambda tile, *_: full.resize(tile.size, R), ("narrative",))
                # Act IV's opaque desktop cover reaches three rows into the
                # frame. Sample the corrected registration or it revives the old one.
                if not controller:
                    bg = self.read(key, low)[1]
                    def cover(tile, *_):
                        x, y = (32, 248) if low else (64, 496)
                        result = bg.crop((x, y, x+tile.width, y+tile.height))
                        result.putalpha(tile.getchannel("A"))
                        return result
                    self.sheet(COVER[controller], low, cover, ("act_iv",))

    def controls(self):
        for quest in (False, True):
            for controller in (False, True):
                for classic in (False, True):
                    key = act_stem(quest, controller, classic)
                    header, _ = decode((self.before/UI/(key+".sprite")).read_bytes())
                    size = header[2], header[4]
                    for low in (0, 1):
                        def act(tile, _, state):
                            return act_cell(size, quest, controller, state).resize(tile.size, R)
                        self.sheet(key, low, act, ("selected", "normal"))
        for low in (0, 1):
            self.sheet(LOCAL+"dialogue_red", low, lambda tile, _, state: effect(tile, state), ACTIONS)
            for name in ("classicquesttab_hover", "questtab_hover", "waypointitem_hover"):
                self.sheet(HOVER+name, low, lambda tile, *_: focus(tile), ("focus",))
            for key, states in ROWS.items():
                self.sheet(key, low, lambda tile, _, state: row_face(tile, state, low, "controller" in key),
                           states)

    def ledger(self):
        keep = {}
        for low in (0, 1):
            for key in (*BASE, *NAV, COVER[1], SPELLS[1]+"skillfooter",
                        "spells/skill_trees/panel_skilltreebg", "panel/waypoints/waypoints_overlay"):
                rel = UI/(key+SUFFIX[low])
                keep[rel.as_posix()] = digest((self.before/rel).read_bytes())
            for icon in (self.before/UI/"spells").glob("*/??skillicon"+SUFFIX[low]):
                if icon.name.startswith("hr"):
                    continue
                keep[icon.relative_to(self.before).as_posix()] = digest(icon.read_bytes())
        for prefix in ("", "controller"):
            for name in ("questlogpaneloriginalhd", "questlogpanelexpansionhd", "skillstreepanelhd"):
                rel = LAY/prefix/(name+".json")
                if rel.as_posix() not in self.files:
                    keep[rel.as_posix()] = digest((self.before/rel).read_bytes())
        info = {
            "runtime_tested": False,
            "source": "Frozen Pass 3. Donor paths below are relative to LIGHTNING_R6/audit/donors.",
            "donors": DONORS,
            "skills": {
                "branches": 96, "general": 2,
                "frames": "0, 1, 2 select the corresponding visible tabs. General uses its own sheet.",
                "band_height_hd": {"desktop": 270, "controller": 130, "general": 126},
                "chaos": "Page 3, frame 0. The previous cut at donor x512 dropped the curl. "
                         "Register donor (256,768)..(1024,1536) at 376/512, keeping the 19px right and "
                         "17px lower insets. Add just the missing left 188px (94 lowend), using the "
                         "existing calibrated mask. No previously visible graph or corner pixels overlap.",
            },
            "quests": {
                "registration": "Boxes below are half-open. Frame coordinates are local to the background. "
                                "Live text remains in parent coordinates. The inherited background begins at (18,0).",
                "desktop": {"frame": [175, 801, 948, 1368], "divider_center_y": 922,
                            "body": [220, 1012, 940, 1352], "act_iv_cover_local": [64, 496, 1069, 804]},
                "controller": {"frame": [149, 826, 1649, 1386], "divider_center_y": 964,
                               "title": [175, 850, 1617, 937], "old_body": [180, 1020, 1622, 1398],
                               "body": [180, 992, 1622, 1370],
                               "fit": "The old body extended four pixels into the outer rail. "
                                      "Move its origin up 28px only. Preserve all 1442 x 378 pixels, "
                                      "leave 16px below it and a 55px title-to-body gap for the divider."},
                "restoration": "Inset 40px corners, alpha .82, centered unscaled divider at .56. "
                               "Act IV desktop cover re-sampled from corrected top rail. "
                               "No change to live labels, state routing, quest icons or dialogue.",
            },
            "waypoints": {
                "native_layout_witnesses_sha256": {
                    "waypointspaneloriginalhd.json": "35563fd6f034a8ab0fe1fba6b598c81d4b0db6198f770a829123e26a51872c49",
                    "waypointspanelexpansionhd.json": "de64be9b8f89936c9107cb6df7e051cf1aaf6958a21b908f9a1af3ca4887ef59",
                    "controller/waypointspaneloriginalhd.json": "bf2bd905097423c661b0f1288428e2f5692c52c0c6c0855a9c36b4e982287195",
                    "controller/waypointspanelexpansionhd.json": "1a85afa1d1fb87551b178b141d7892b1c5fb1ab749c026984eb300f94a87e293"
                },
                "routing": "Native Waypoints:SelectTab and Waypoints:SelectWaypoint. Four or five Acts. "
                           "Current, selectable and locked are separate aliases. Preserve all functional "
                           "symbols, their halos, terror zones, focus geometry and divider pixels.",
                "row_order": "First two selectable frames use native [0,1]. The existing third "
                             "desktop cell retains its darker press appearance. Runtime reachability untested.",
            },
            "proof": "Offline composites only. Labels and sample line breaks are illustrative. "
                     "No availability or runtime interaction was tested.",
            "preserved": dict(sorted(keep.items())), "files": dict(sorted(self.files.items())),
        }
        save(self.out/REPORT, (json.dumps(info, indent=2)+"\n").encode())

    def label(self, im, xy, text, size=32, anchor="mm", color="#d4bd91"):
        font = ImageFont.truetype(str(self.font), size) if self.font else ImageFont.load_default(size=size)
        ImageDraw.Draw(im).text(xy, text, fill=color, font=font, anchor=anchor, stroke_width=1,
                                stroke_fill="#0e0c0a")

    def atlas_cell(self, key, index, low=0):
        head, im = self.read(key, low)
        return im.crop(interval(head, index))

    def act_proof(self, controller, quest, classic, selected):
        bg = self.read((QLOG if quest else NAV)[controller], 0)[1]
        key = act_stem(quest, controller, classic)
        if quest:
            x, y = (90, 4) if controller else (57, 142)
            step = (392 if classic else 315) if controller else (254 if classic else 203)
            if selected == 3:
                bg.alpha_composite(self.read(COVER[controller], 0)[1],
                                   (319, 472) if controller else (64, 496))
        else:
            x, y = (105, 16) if controller else (148, 201)
            step = (391 if classic else 315) if controller else (215 if classic else 173)
        for j, label in enumerate(("I", "II", "III", "IV", "V")[:5-classic]):
            cell = self.atlas_cell(key, int(j != selected))
            bg.alpha_composite(cell, (x+step*j, y))
            self.label(bg, (x+step*j+cell.width//2, y+(60 if controller else 34)), label,
                       38 if controller else 34, color="#ffe1a0" if j == selected else "#bda783")
        return bg

    def previews(self):
        for pad, device in enumerate(("desktop", "controller")):
            for low, quality in enumerate(("hd", "lowend")):
                for k in range(4 if pad else 3):
                    name = ("chaos", "eldritch", "demon", "general")[k]
                    source = SPELLS[pad]+("waskilltree" if k < 3 else "skilltreeextra")
                    layer = self.atlas_cell(source, k if k < 3 else 0, low)
                    canvas = self.read(BASE[pad], low)[1]
                    canvas.alpha_composite(layer, ((9, 2) if low else (19, 4)) if k == 3 else (0, 0))
                    canvas.save(self.proof/f"{device}-{name}-{quality}.png")
            for quest, family in enumerate(("waypoints", "quests")):
                page = self.act_proof(pad, quest, False, 3)
                if quest:
                    # Proof-only type and sample wrapping. No fabricated live quest data.
                    strings = json.loads((PACK/"audit/donors/quest/native-source/native-ui-string-extract.json")
                                         .read_bytes())["entries"]
                    self.label(page, (878, 894) if pad else (559, 856), strings[1]["enUS"], 36)
                    for n, line in enumerate(strings[2]["enUS"].replace(" in a ", "\nin a ").splitlines()):
                        self.label(page, (883, 1018+44*n) if pad else (202, 1035+43*n), line,
                                   30 if pad else 26, anchor="mm" if pad else "lm", color="#c9bba1")
                    if not pad:
                        page.alpha_composite(self.atlas_cell(LOCAL+"dialogue_red", 0), (327, 1402))
                        self.label(page, (563, 1446), "Play Quest Dialogue", 30)
                    page.crop((0, 790, page.width, page.height)).save(self.proof/f"{device}-instructions.png")
                else:
                    row_keys = [k for k in ROWS if ("controller" in k) == bool(pad)]
                    x, y, step = (20, 128, 140) if pad else (152, 264, 123)
                    for n, (key, idx) in enumerate(((row_keys[1], 0), (row_keys[0], 0),
                                                    (row_keys[0], 1), (row_keys[2], 0))):
                        page.alpha_composite(self.atlas_cell(key, idx), (x, y+step*n))
                    if pad:
                        page.alpha_composite(self.atlas_cell(HOVER+"waypointitem_hover", 0), (x-17, y+2*step-17))
                page.save(self.proof/f"{device}-{family}.png")
                # Every label and every active/inactive selection in both arrangements.
                rows = []
                for classic in (False, True):
                    for selected in range(5-classic):
                        proof = self.act_proof(pad, quest, classic, selected)
                        top = (0 if pad else 140) if quest else (14 if pad else 199)
                        rows.append(proof.crop((0, top, proof.width, top+(124 if pad else 74))))
                strip = Image.new("RGBA", (rows[0].width, rows[0].height*len(rows)))
                for i, row in enumerate(rows):
                    strip.paste(row, (0, i*row.height))
                strip.save(self.proof/f"{device}-{family}-all-acts.png")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("before", "out", "proof", "font"):
        parser.add_argument("--"+arg, type=Path, required=arg in ("before", "out"))
    build = Build(parser.parse_args())
    build.skills()
    build.quests()
    build.controls()
    build.ledger()
    if build.proof:
        build.previews()
    print(f"{len(build.files)} checks, {sum(item['changed'] for item in build.files.values())} changed files")


if __name__ == "__main__":
    main()
