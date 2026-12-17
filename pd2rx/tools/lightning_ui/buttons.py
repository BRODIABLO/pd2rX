"""Compile Pass 3 controls from an untouched Pass 2 checkout and stock data.

Set LIGHTNING_R2 to the verified Pass 2 donor pack. Run with Python, Pillow
and NumPy, --source <Pass2 root> --native <extracted data> --dest <staging>
--proof <outside checkout>. Stock inputs are relative to hd/global/ui in
--native, drawn from the same D2R build as the Pass 2 worktree. The report
records the exact prior bytes for each HD and lowend resource.
"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import struct

import numpy as np
from PIL import Image, ImageDraw

from button_effect import transfer, SELECTED, INACTIVE, HOVER, PRESS
from r2 import stone
from skills_quests import tab
from verify_options import jsonc, widgets


UI = Path("files/data/hd/global/ui")
LAY = Path("files/data/global/ui/layouts")
REPORT = Path("pd2rx/docs/lightning-ui/pass3/buttons.json")
LOCAL = "panel/pd2rx/lightning/"
SET = LOCAL + "settings/"
COS = LOCAL + "cosmetics_tab"
F = "frontend/hd/final/"
PAD = "controller/hoverimages/"
EXT = (".sprite", ".lowend.sprite")
HEADER = struct.Struct("<4sHH8I")
LEGEND = {
    "N": "rest or untoggled", "P": "pressed", "H": "hover",
    "S": "selected or checked", "SP": "selected pressed", "SH": "selected hover",
    "D": "disabled", "F": "focus layer", "-": "keep source, no separate supported state",
}


def mappings():
    """Name the states by actual consumer, including nonuniform and shared slots."""
    table = {}

    def add(family, route, keys, order, kind="glyph"):
        for key in keys.split():
            assert key not in table
            table[key] = dict(family=family, route=route, order=order.split(), kind=kind)

    # Roster targets use three different bindings even within the same row.
    add("FE-01", "MainMenuButtonRibbon, NavGold overlay only", "ProjectMenu/NavGold", "N P D H")
    add("FE-03", "CharacterSelectPanel Create shares 1 for disabled and default press",
        "ProjectMenu/Create", "N D H")
    add("FE-03 FE-09", "CharacterSelectPanel Delete / Convert, MainMenuPanel settings",
        " ".join(F+"frontend_"+s for s in ("delete", "convert", "d2rloader_cog")), "N P H D")
    add("FE-09", "MainMenuPanel notifications", F+"frontend_d2rloader_notifications", "N H P D")
    add("FE-10", "MainMenuPanel TCP also uses 0 disabled", "ProjectMenu/Shop_Button", "N H P")
    add("FE-03", "CharacterSelectPanel active, inactive, disabled first tab only",
        F+"frontend_tabs", "S N D", "tab")
    add("FE-04", "CharacterCreatePanel toggles share 1 for pressed and selected",
        F+"frontend_hardcoreiconlarge "+F+"frontend_laddericonlarge", "H S N SH")
    add("FE-04 FE-11 FE-10", "CharacterCreatePanel, CreditsModal, TCPIPPanel",
        F+"frontend_buttonlarge "+F+"frontend_buttonmed", "N P D H", "action")
    add("FE-11", "CinematicsModal", F+"cinematics/cinematicsbtn", "N P D H", "action")
    add("FE-05", "CharacterDifficultyModal", "ProjectMenu/ButtonMed_R", "N P D H", "action")
    add("FE-06 FE-07 NAV-01", "ConfirmationModal Confirm / Dismiss and NPC dialog",
        SET+"modalbutton", "N P D H", "action")
    add("FE-07", "Fallback shared modal sheet, matched to settings/modalbutton",
        "panel/modals/modalbutton", "N P D H", "action")
    add("FE-08 IG-02", "SettingsPanel, calibration and keybinding widgets",
        " ".join(SET+k for k in ("action", "calibration", "small")), "N P D H", "action")
    add("FE-08 IG-02", "SettingsPanel active0 inactive1, spare pair preserved",
        SET+"tabs", "S N - -", "tab")
    add("FE-08 IG-02 IG-03 CH-02 CH-03 IT-02", "ToggleButtonWidget and static checked overlays",
        SET+"check lobby/creategame/creategame_advancedcheckbox", "N P D H S SP SH", "check")
    add("IG-01 IG-03", "PauseLayout and controller EscapeMenu",
        "pausemenu/pausebutton controller/panel/escapemenu/escapeoptions_button", "N P D H", "action")

    add("CH-01 IT-01", "ChronicleTabs, CosmeticsPanel tab overlays share pressed/selected 1",
        "panel/chronicle/chronicle_tabs", "N S", "tab")
    add("CH-02", "ChronicleBaseListPanel category toggles",
        "panel/chronicle/slot_list_small panel/chronicle/slot_list_medium", "N S", "tab")
    add("CH-02", "ChronicleBaseListPanel decorated category",
        "panel/chronicle/slot_list_small_golddeco", "N S", "decorated")
    add("CH-02", "ChronicleBaseListPanel BtnCollapse",
        "panel/chronicle/btn_collapse", "N H P D S SH SP D")
    add("CH-02 CH-03", "Chronicle rewards opener shares both toggle banks",
        "panel/chronicle/btn_view_rewards", "N H P D", "action")
    add("IT-01 CH-03", "CosmeticsPanel picks and highlight layer, 1 also hover/press",
        "panel/chronicle/slot_reward", "N S -", "tab")
    add("PN-01 PN-02", "CharacterStatsPanel and HirelingInventoryPanel advanced stats",
        LOCAL+"advance", "N P D H")
    add("PN-01", "Attribute plus, desktop explicit and controller icon sheet",
        LOCAL+"character_sheet_levelupbutton "+LOCAL+"pad_charactersheet_v2_levelupbutton", "N H P D")
    add("PN-03", "QuestLog original and inherited expansion, both input modes",
        " ".join(LOCAL+base+suffix for base in ("quest_log_questlogtab", "pad_questlog_v2_questlogtab")
                 for suffix in ("", "_classic")), "S N", "tab")
    add("PN-03", "QuestLog speech and cancel", LOCAL+"dialogue_red", "N P D H", "action")
    add("IT-01", "PlayerInventoryOriginalLayout hidden on/off tab pair, press also uses 2",
        COS, "N H S", "tab")
    add("IT-01 IT-04", "PlayerInventory lock overlays, hover and disabled follow resting frames",
        "panel/pd2r/inventory_lock", "N P S SP")
    add("IT-01 IT-02 IT-04", "Inventory / stash gold and controller gold_button",
        "panel/goldbutton controller/panel/stash/v2/button_small", "N P D H")
    add("IT-05", "HoradricCube, SacrificeAltar and VendorPanel service actions",
        "panel/horadric_cube/transmutebutton panel/vendors/gambling_refresh_button "
        "panel/vendors/repair_button panel/vendors/repairall_button", "N P H")
    add("IT-05", "TradeLayout and controller Accept", "panel/trade/acceptbutton", "N P D H")
    add("IT-05", "Controller VendorPanel tabs", "controller/panel/vendor/v2/vendortabs", "S N", "tab")
    add("NAV-01", "Waypoint panels, original and inherited expansion, both input modes",
        "panel/waypoints/waypoints_tab panel/waypoints/waypoints_tab_original "
        "controller/panel/waypoints/v2/waypointstab controller/panel/waypoints/v2/waypointstab_classic",
        "S N", "tab")

    add("CTL-01", "CloseButton, SettingsPanel, QuestLog, Stats, Chronicle, Cube, Waypoints",
        "panel/closebtn_4x "+LOCAL+"closebtn_4x "+LOCAL+"exit_red "+SET+"close", "N P D H")
    add("CTL-02", "_profilehd SettingsSliderLeft/RightButtonFields and SettingsNumericUp/DownButtonFields",
        "pausemenu/leftarrow pausemenu/rightarrow "+F+"frontend_scrolldownbtn "+F+"frontend_scrollupbtn",
        "N P D H")
    add("CTL-02", "Implicit CarouselWidget bracket pair",
        "frontend/hd/frontend_bracketleft frontend/hd/frontend_bracketright", "N P D H")
    add("CTL-02", "Implicit DropdownListWidget cap/tile sets, keep the three pieces aligned",
        " ".join("panel/"+base+"_"+side for base in ("dropdownbutton", "dropdownbutton_large", "dropdowntile")
                 for side in ("left", "right", "center")), "N P D H")
    add("CTL-04", "Party eye and HUD quest actions", "panel/party/eyebtn panel/hud_02/quest_button", "N P D H")
    add("CTL-04", "PartyPanel invite and leave",
        "panel/party/invitebutton panel/party/leavepartybutton", "N P D H", "action")
    add("CTL-04", "PartyPanel off/on",
        "panel/party/lootbody panel/party/squelch", "N P D H S SP SH")
    add("CTL-04", "PartyPanel PvP reverses the toggle banks", "panel/party/pvp", "S SP D SH N P H")
    add("CTL-04", "ChatPanel friends and dropdown, dropdown also uses 2 when open",
        "lobby/final/friends_button lobby/final/lobbydropdown", "N P H")
    add("CTL-04", "HUD actions", " ".join("panel/hud_02/"+k for k in
        ("automap", "inventory", "messages", "pausemenu")), "N P H")
    add("CTL-04", "HUD statusUpdate repeats N/P/H with alert red, preserve it",
        "panel/hud_02/character panel/hud_02/questlog panel/hud_02/skilltree", "N P H N P H")
    add("CTL-04", "HUD RunButton inactive/active banks", "panel/hud_02/sprint", "N P H S SP SH")
    add("CTL-04", "Controller RunButton, identical walk and run pairs, no distinct press imagery",
        "controller/hud/sprint", "N N S S")
    add("CTL-04", "Controller HUD level up, only two visible cells", "controller/hud/levelupbutton", "N P")

    # A focus asset carries one mask. Host button indices do not apply to it.
    for families, masks in (
        ("FE-01 FE-03 FE-04 FE-05 FE-10 FE-11", "frontendbuttonmed frontendbuttonlarge_hover "
            "frontendbuttonlarge characterlistselection_hover charactertoggle_hover "
            "cinematics_hover onlinegameplay_hover"),
        ("FE-06 FE-07 IG-01", "modalbutton_hover escapeoptionsbutton_hover"),
        ("FE-08 IG-02 CTL-02 CTL-03", "carousel_hover checkbox_hover dropdown_hover numericinput_hover "
            "slider_hover createtextinputl_hover"),
        ("PN-01 PN-03 PN-04", "levelupbutton_hover questtab_hover classicquesttab_hover"),
        ("IT-01 IT-04 IT-05", "goldbutton_hover transmute_hover stashtab_hover accepttrade_hover"),
        ("NAV-01", "waypointitem_hover"),
        ("CTL-04", "chatdropdown_hover partybutton_hover invite_hover"),
    ):
        add(families, "Controller focusIndicatorFilename or inherited focus profile",
            " ".join(PAD+key for key in masks.split()), "F", "focus")
    add("FE-08 IG-02", "Small action controller focus", SET+"smallfocus", "F", "focus")
    return table


def digest(raw):
    return sha256(raw).hexdigest()


def unpack(raw):
    magic, version, fw, width, height, _, count, _, _, _, _ = HEADER.unpack_from(raw)
    assert magic in (b"SpA1", b"SPa1") and version == 31 and 0 < fw*count <= width
    assert len(raw) == HEADER.size+4*width*height
    return fw, count, Image.frombytes("RGBA", (width, height), raw[HEADER.size:])


def rect(sheet, fw, count, i):
    x = round((sheet.width-fw)*i/max(count-1, 1))
    return x, 0, x+fw, sheet.height


def face_bounds(src):
    """Keep shaped lower skirts, translucent corners and soft outer shadows."""
    solid = np.asarray(src.getchannel("A")) > 165
    xs = np.flatnonzero(solid.mean(axis=0) > .64)
    ys = np.flatnonzero(solid.mean(axis=1) > .64)
    assert xs.size and ys.size
    return int(xs[0]), int(ys[0]), int(xs[-1])+1, int(ys[-1])+1


def plate(src, state, kind):
    x, y, end, bottom = face_bounds(src)
    size = end-x, bottom-y
    active = state not in ("N", "D")
    face = Image.alpha_composite(stone(size), tab(size, active))
    if state != "S":
        face = transfer(face, state[-1])
    out = src.copy()
    out.paste(face, (x, y))
    if kind == "decorated":
        out.paste(src.crop((0, 0, 29, src.height)))
    if kind == "check" and state.startswith("S"):
        # The seven-cell sheet has native checked glyphs in the last three.
        # Reuse their exact contours, including the pressed offset.
        mask = Image.new("L", src.size)
        inner = 13, 14, 58, 51
        a = src.crop(inner).convert("L").point(lambda v: min(255, max(0, (v-134)*5)))
        mask.paste(a, inner)
        out.paste(src, mask=mask)
    if kind in ("tab", "action"):
        # Keep the existing indicator jewel(s), without adding new indicators.
        r, _, b, a = np.asarray(src).astype(np.int16).transpose(2, 0, 1)
        yy, xx = np.ogrid[:src.height, :src.width]
        blue = (b-r > 70) & (a > 200)
        for region in (xx < src.width/3, xx > src.width*2/3,
                       (xx >= src.width/3) & (xx <= src.width*2/3)):
            ys, xs = np.where(blue & region)
            if xs.size:
                px, py = round(xs.mean()), round(ys.mean())
                radius = 13 if kind == "tab" else 18
                # A clipped diamond fits within the native metal recess.
                mask = abs(xx-px)+abs(yy-py) <= radius
                out.paste(src, mask=Image.fromarray(mask))
    return out


def render(tile, state, kind):
    if state == "-":
        return tile
    if kind in ("glyph", "focus"):
        # Filter the visible glyph in-place instead of covering it with a
        # rectangular plate. Red and blue symbols keep their source identity.
        result = transfer(tile, {"H": "SH", "P": "SP"}.get(state, state))
        if kind == "glyph" and state not in ("N", "D"):
            # Gold on already illuminated metal can clip away the relief.
            # Ease off at specular highlights and preserve black shadows.
            ramp = tile.convert("L").point(lambda v: min(255, v*14, (255-v)*3))
            return Image.composite(result, tile, ramp)
        return result
    return plate(tile, state, kind)


def build_sheet(raw, mapping, hd=None):
    fw, n, image = unpack(raw)
    order, kind = mapping["order"], mapping["kind"]
    assert len(order) == n, (mapping, fw, n)
    frames = []
    for i, state in enumerate(order):
        box = rect(image, fw, n, i)
        tile = image.crop(box)
        if hd is not None and kind not in ("glyph", "focus") and state != "-":
            result = hd[i].resize(tile.size, Image.Resampling.LANCZOS)
        else:
            result = render(tile, state, kind)
        result.putalpha(tile.getchannel("A"))
        image.paste(result, box)
        frames.append(result)
    cooked = raw[:HEADER.size]+image.tobytes()
    assert cooked[43::4] == raw[43::4]
    return cooked, frames


def write(path, raw):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(raw)


def read_sheet(source, native, key, ext):
    if key == COS:
        # Match the original cosmetics_art.py strip. Its launcher-generated
        # underline stays independent and cannot overwrite this new alias.
        w, h = (300, 60) if ext == EXT[0] else (150, 30)
        tile = Image.new("RGBA", (w*3, h), (0, 0, 0, 255))
        raw = HEADER.pack(b"SpA1", 31, w, w*3, h, 0, 3, 0, 0, w*h*12, 4)+tile.tobytes()
        return "cosmetics_art.py geometry", raw
    if key == PAD+"frontendbuttonlarge":
        # CharacterCreate uses the short spelling of the MainMenu focus.
        key += "_hover"
    path = source/UI/(key+ext)
    if path.exists():
        return "Pass 2", path.read_bytes()
    return "stock", (native/"hd/global/ui"/(key+ext)).read_bytes()


def donor(source, proof):
    """Prove the actual skill-page overlay and recompute the icon press response."""
    ratios = []
    inputs = {}
    for folder in ("spells/skill_trees", "controller/panel/spells/v2"):
        pad = folder.startswith("controller")
        names = sorted((source/UI/folder).glob("??skilltree.sprite"))
        assert len(names) == 8
        for path in names:
            data = path.read_bytes()
            inputs[path.relative_to(source).as_posix()] = digest(data)
            fw, count, sheet = unpack(data)
            assert count == 3 and sheet.width == (fw+2)*3
            for idx in range(3):
                for col in range(3):
                    x, y, w, h = (269+314*col, 17, 313, 96) if pad else (136+297*col, 161, 294, 89)
                    x += idx*(fw+2)
                    expected = tab((w, h), col == idx)
                    # The jewel crosses only the bottom edge. Compare field,
                    # sides, upper rail and corners to the real compiled sheet.
                    sample = sheet.crop((x, y, x+w, y+h-24))
                    assert sample.tobytes() == expected.crop((0, 0, w, h-24)).tobytes(), (path, idx, col)
            if proof and path.name == "amskilltree.sprite":
                x, y, end, bottom = (269, 17, 1210, 127) if pad else (136, 161, 1024, 263)
                preview = stone((end-x, (bottom-y)*3))
                for i in range(3):
                    ox = (fw+2)*i
                    preview.alpha_composite(sheet.crop((x+ox, y, end+ox, bottom)), (0, (bottom-y)*i))
                preview.save(proof/("skill-tab-controller.png" if pad else "skill-tab-desktop.png"))
    for path in sorted((source/UI/"spells").glob("*/*skillicon.sprite")):
        if path.name[:2] not in ("am", "as", "ba", "dr", "ne", "pa", "so", "wa"):
            continue
        data = path.read_bytes()
        inputs[path.relative_to(source).as_posix()] = digest(data)
        fw, n, im = unpack(data)
        assert fw == 130 and n % 2 == 0 and im.width == n*132
        a = np.asarray(im)[:, :, :3].reshape(im.height, n, fw+2, 3)[:, :, :fw]
        means = a.mean(axis=(0, 2))
        for i in range(0, n, 2):
            if (means[i] > 0).all():
                ratios.append(means[i+1]/means[i])
        if proof and path.name == "amskillicon.sprite":
            im.crop((0, 0, 8*(fw+2), im.height)).save(proof/"skill-press-pairs.png")
    for name in ("skillstreepanelhd.json", "controller/skillstreepanelhd.json"):
        inputs[(LAY/name).as_posix()] = digest((source/LAY/name).read_bytes())
    assert len(ratios) == 259 and np.allclose(np.median(ratios, axis=0), PRESS, atol=1.e-8, rtol=0)
    return {
        "sources": inputs, "selected": SELECTED, "inactive": INACTIVE, "hover_rgb": HOVER,
        "pressed_rgb": PRESS, "icon_pairs": len(ratios),
        "tab": "Actual Pass 2 skill pages, 0/1/2 select a class branch. "
               "The local .36 trim is at 100% or 74% opacity. Preserve each consumer's existing jewel.",
        "hover": "SkillsTreePanel.hoverButtonTint, RGB only. Preserve original alpha masks.",
        "press": "Median per-channel gain on nonempty HD class skillButtonFile normal/pressed pairs.",
        "disabled": "The skill tabs have no disabled frame. For controls that own one, "
                    "attenuate the inactive surface again using its measured alpha.",
    }


def preview(rows, proof):
    for start in range(0, len(rows), 18):
        sheet = Image.new("RGB", (1460, 9*122), (28, 27, 30))
        draw = ImageDraw.Draw(sheet)
        for index, (key, mapping, tiles) in enumerate(rows[start:start+18]):
            x = (index % 2)*730
            y = (index//2)*122
            draw.text((x+4, y+1), key+"    "+" / ".join(mapping["order"]), fill="ivory")
            for tile in tiles:
                tile = tile.copy()
                tile.thumbnail((716//len(tiles), 97), Image.Resampling.LANCZOS)
                sheet.paste(tile, (x+4, y+16), tile)
                x += tile.width+1
        sheet.save(proof/f"states-{start//18+1}.png")


def consumers(source, native, controls):
    """Attach layout witnesses, including inherited fields, to the state map."""
    canonical = {key.lower(): key for key in controls}
    canonical["panel/pd2r/cosmetics_tab"] = COS
    profile = jsonc(source/LAY/"_profilehd.json")
    witnesses = {key: set() for key in controls}

    def record(owner, name, fields):
        for field, value in fields.items():
            if not isinstance(value, str) or not field.lower().endswith(("filename", "filepath")):
                continue
            if value.startswith("$"):
                value = profile.get(value[1:], "")
            if not isinstance(value, str):
                continue
            key = canonical.get(value.replace("\\", "/").lower().lstrip("/"))
            if key:
                # Repeated list entries share one effective frame mapping.
                frames = [f"{k}={v}" for k, v in fields.items() if "frame" in k.lower()]
                detail = " ".join(frames) if controls[key]["kind"] != "focus" else ""
                witnesses[key].add((owner, name, field, detail))

    for name, value in profile.items():
        if isinstance(value, dict):
            record("_profilehd.json", name, value)
        elif name.endswith("FocusIndicatorFilename"):
            record("_profilehd.json", name, {"filename": value})
    stock = native/"global/ui/layouts"
    for folder in (source/LAY, stock):
        for path in sorted(folder.rglob("*hd.json")):
            rel = path.relative_to(folder)
            if folder == stock and (source/LAY/rel).exists():
                continue
            for node in widgets(jsonc(path)):
                f = node.get("fields", {})
                if isinstance(f, str) and f.startswith("$"):
                    f = profile.get(f[1:], {})
                if isinstance(f, dict):
                    record(rel.as_posix(), node.get("name", ""), f)

    for key, values in witnesses.items():
        group = {}
        for owner, name, field, detail in sorted(values):
            entry = f"{owner} {field} {detail}".strip()
            group.setdefault(entry, []).append(name)
        controls[key]["bindings"] = [
            f"{entry} (e.g. {names[0]}, {len(names)} matching widgets)" for entry, names in group.items()
        ]
        if not group:
            assert key.startswith(("panel/dropdown", "frontend/hd/frontend_bracket", "panel/modals/")), key
            controls[key]["bindings"] = ["Implicit resource or fallback. See route."]


def run(source, native, dest, proof):
    assert source.resolve() != dest.resolve()
    assert not (source/REPORT).exists(), "Supply a Pass 2 source, not previously transformed sprites"
    if proof:
        proof.mkdir(parents=True, exist_ok=True)
    report = {
        "donor": donor(source, proof), "legend": LEGEND, "controls": mappings(),
        "scope": [
            "Offline art and binding evidence only. No live focus, action or pressed timing qualification.",
            "No buttons on FE-02 itself. PN-04 supplies the donor. IT-03 and related Stash/Thin, weapon swap and waypoint row controls are built separately.",
            "No generic remap for shared pressed/disabled frames, passive thumbs, invisible QuickPlay art, quest status sheets, HUD indicators or map hit proxies.",
            "Native controller HUD levelup has two cells despite disabledFrame 2. No invented cell. Panel/BuySellBtn was absent in the stock data extraction.",
            "GameVersionInfoButton explicitly shares frame 0 for press and rest. Other icon frames lack an established route. The source is unchanged.",
            "Validation of loader-created widgets, runtime-selected aliases and semantic overlays still requires gameplay.",
        ],
    }
    consumers(source, native, report["controls"])
    rows = []
    for key, mapping in report["controls"].items():
        hd = None
        for ext, label in zip(EXT, ("hd", "lowend")):
            origin, raw = read_sheet(source, native, key, ext)
            result, frames = build_sheet(raw, mapping, hd)
            write(dest/UI/(key+ext), result)
            mapping[label] = dict(source=origin, before=digest(raw), after=digest(result),
                                  size=frames[0].size, alpha=digest(raw[43::4]))
            if hd is None:
                hd = frames
                if proof:
                    rows.append((key, mapping, frames))
    path = LAY/"playerinventoryoriginallayouthd.json"
    raw = (source/path).read_bytes()
    old = rb"PANEL\\pd2r\\cosmetics_tab"
    assert raw.count(old) == 4
    write(dest/path, raw.replace(old, COS.encode()))
    write(dest/REPORT, (json.dumps(report, indent=2)+"\n").encode())
    if proof:
        preview(rows, proof)
    print(f"Compiled {len(report['controls'])} control sheets, HD and lowend")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("source", "native", "dest", "proof"):
        parser.add_argument("--"+key, type=Path, required=key != "proof")
    run(**vars(parser.parse_args()))

