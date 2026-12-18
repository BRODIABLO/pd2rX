"""Compile R3 07, 08 and 12 from the frozen R2 inputs. No game or Git operations."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct

import numpy as np
from PIL import Image

from button_effect import transfer
from panels import C, G, L, P, LAY, UI, load, start, row
from r2 import PACK, stone
from verify_options import jsonc, widgets

RESAMPLE = Image.Resampling.LANCZOS
ROSTER = G + "MainMenuR_R"
FACE = "e274cf79ebf065b1d43769790a7fd8e2c2cb01e1f4d46a945b7cfa2d927e6bca"
# The live Character list ends at 1830. MainMenuR_R owns the visible rule.
# The effective origins are -651 -75 and 0 relative to the right screen edge.
# Button centers in the 650px plate are 85, 205, 325, 445 and 565 (±0.5px).
POSITIONS = {
    "characterselectpanelhd": {
        "CreateCharacter": ((116, 1840), (115, 1814)),
        "DeleteCharacter": ((236, 1840), (234, 1814)),
        "ConvertCharacter": ((356, 1840), (354, 1814)),
    },
    "mainmenupanelhd": {
        "TCP": ((-250, 1880), (-250, 1854)),
        "D2RLoaderSettingsButton": ((-132, 1880), (-132, 1854)),
    },
    "mainmenubuttonribbonhd": {"ProjectWordmark": ((138, 24), (138, 44))},
    "pauselayouthd": {"ProjectWordmark": ((-220, 59), (-220, 83))},
    "pauselayoutgardenhd": {"ProjectWordmark": ((-220, 59), (-220, 83))},
}

# Inclusive spans of existing horizontal metal in native HD space. Gaps between
# columns, recesses, gear, end caps of the perimeter and stone stay untouched.
BANDS = {
    L+"character_sheet_character_background": [
        (135,142),(308,319),(419,420),(460,461),(518,519),(627,627),(716,717),
        (728,729),(827,828),(937,937),(973,973),(1038,1038),(1137,1137),
        (1145,1146),(1164,1165),(1252,1253),(1353,1353),(1362,1372)],
    L+"pad_charactersheet_v2_charactersheet_bg": [
        (127,133),(288,299),(393,394),(432,432),(486,486),(587,588),(671,672),
        (683,684),(776,776),(878,879),(912,912),(973,973),(1066,1066),
        (1074,1074),(1091,1092),(1174,1175),(1269,1269),(1279,1288)],
    L+"advancedcharactersheet_advancedcharactersheet_bg": [(132,137)],
    P+"hireling_background": [
        (149,154),(896,907),(1056,1061),(1150,1151),(1232,1233),(1314,1317),
        (1398,1399),(1480,1483)],
    P+"hireling_controller_background": [
        (845,855),(1083,1087),(1194,1196),(1198,1200),(1284,1286),(1288,1290),
        (1379,1380),(1385,1386),(1475,1476),(1479,1480),(1575,1576)],
    "panel/waypoints/waypoints_base": [(137,142)],
    ROSTER: [(1827,1832)],
}
ROWS = {
    "panel/waypoints/waypoints_button": "NHP",
    "panel/waypoints/waypoints_button_active": "SHP",
    "panel/waypoints/waypoints_button_disabled": "DD",
    C+"waypoints/v2/waypointselectable": "NH",
    C+"waypoints/v2/waypointcurrent": "S",
    C+"waypoints/v2/waypointunselectable": "D",
}


def write_layout(before, output, key, positions):
    """Limit changes to rect coordinates and verify every unrelated field."""
    name = LAY/(key+".json")
    src = before/name
    doc = jsonc(src)
    raw = src.read_bytes().decode("utf-8")
    for widget, (old, new) in positions.items():
        target, = [w for w in widgets(doc) if w.get("name")==widget]
        rect = target["fields"]["rect"]
        assert (rect["x"], rect["y"]) == old, widget
        pattern = r'"name":\s*"'+widget+r'"[^{}]*"fields":\s*\{.*?"rect":\s*\{[^{}]*\}'
        match, = re.finditer(pattern, raw, flags=re.S)
        body = match[0]
        for axis, source, dest in zip("xy", old, new):
            body, count = re.subn(r'("'+axis+r'":\s*)'+str(source)+r'(?=\s*[,}])',
                                  lambda m: m[1]+str(dest), body)
            assert count == 1, widget
        raw = raw[:match.start()]+body+raw[match.end():]
        rect.update(x=new[0], y=new[1])
    path = output/name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(raw.encode("utf-8"))
    assert jsonc(path) == doc, name


def lift_metal(src, key, record):
    """Recover contrast only within the existing warm relief over neutral stone."""
    a = np.array(src)
    bg = np.asarray(stone(src.size))
    inset = 35 if key != ROSTER else 31
    if key.startswith(L+"pad_"):
        inset = 44
    for first, last in BANDS[key]:
        strip = np.s_[first:last+1, inset:-inset, :3]
        old = a[strip].astype(np.float32)
        r, g, b = old.transpose(2,0,1)
        residual = r - bg[strip][:,:,0]
        metal = (r>b) & (residual>0)
        # Lift the thinnest antialiased rails first. Leave highlights intact.
        strength = np.clip(residual/18, 0, 1)**.56
        factor = strength*np.clip((215-r)/176,0,1)
        new = old + factor[:,:,None]*np.array([74,55,33])
        result = np.where(metal[:,:,None], np.rint(new), old).astype(np.uint8)
        a[strip] = result
        changed = result[:,:,0] > r
        assert changed.any(), (key, first)
        record.append([first, last, int(changed.sum()), round(float(r[changed].mean()),1),
                       round(float(result[:,:,0][changed].mean()),1)])
    out = Image.fromarray(a)
    if key == ROSTER:
        file = PACK/"donors/exit/approved-demon-rgba.png"
        assert hashlib.sha256(file.read_bytes()).hexdigest() == FACE
        donor = Image.open(file).convert("RGBA")
        assert donor.size == (1378,481)
        width = 504
        height = round(width*donor.height/donor.width)
        # Passive detail in the exclusive selection plate. Never adds a hit target.
        out.alpha_composite(donor.resize((width,height),RESAMPLE), ((src.width-width)//2,1954))
    return out


def waypoint(src, state):
    """Keep existing row order, alpha, glyphs, and selected blue halo."""
    g = np.array(src)
    if state in ("H", "P", "S"):
        effect = np.asarray(transfer(src,state))
        # Preserve blue activation and the entire icon field. Apply the
        # response to the same translucent material on both sides of the icon.
        fill = np.all(g == g[src.height//2,src.width//2], axis=2)
        g[fill] = effect[fill]
    # Preserve the 2px rail and its vertical cap. No new separator texture.
    lo = src.height-3
    rail = g[lo:lo+2]
    mask = np.all(rail[:,:,:3] == [154,122,78],axis=2)
    assert mask.sum() >= (src.width-2)*2
    rail[mask,:3] = (178,141,90)
    rail[mask,3] = {"N":178,"H":240,"P":211,"S":228,"D":119}[state]
    return Image.fromarray(g)


def roster_focus(native, output):
    """Fit the Create focus to its small square without resizing shared focus art."""
    alias = L+"roster_create_focus"
    source = native/"characterselectpanelhd.json"
    assert hashlib.sha256(source.read_bytes()).hexdigest() == "32fa6810b1d0596587b63d3688a74ebb68e4635f03aed629d5b25c1e2d91c732"
    text = source.read_text(encoding="utf-8-sig")
    # The native legend repeats style. Use its qualified path for the base
    # style, retaining the nested drop shadow and both original values.
    text, count = re.subn(r'"text": \{\s*"style": "\$StyleButtonLegend",\s*"style": \{',
                          '"text/style": "$StyleButtonLegend",\n                                        "text": {\n                                            "style": {', text)
    assert count == 3
    text, count = re.subn(r'"Controller/HoverImages/FrontEndButtonMed",\s*"focusIndicatorOffset": \{ "x": 0, "y": 0 \}',
                          f'"{alias}",\n                                "focusIndicatorOffset": {{ "x": -10, "y": -10 }}', text)
    assert count == 1
    path = output/LAY/"controller/characterselectpanelhd.json"
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text(text,encoding="utf-8",newline="\n")
    for low in (False, True):
        ext = ".lowend.sprite" if low else ".sprite"
        header, src, fw, n = load(native/("frontendbuttonmed"+ext))
        assert n == 1 and src.size == ((256,79) if low else (512,158))
        if not low:
            # The stock three-pixel inner line starts at 18. Keep the native
            # corner radius, sample edges at 1:1, and fade the last halo pixels.
            a = np.array(src)
            a = a[np.r_[8:62,96:150]][:,np.r_[8:63,449:504]]
            y,x = np.ogrid[:108,:110]
            fade = np.clip(np.minimum(np.minimum(x,109-x),np.minimum(y,107-y))/7,0,1)
            a[:,:,3] = np.rint(a[:,:,3]*fade)
            art = transfer(Image.fromarray(a),"F")
        else:
            art = art.resize((55,54),RESAMPLE)
        raw = bytearray(header[:40])
        struct.pack_into("<HII",raw,6,art.width,art.width,art.height)
        struct.pack_into("<I",raw,32,art.width*art.height*4)
        path = output/UI/(alias+ext)
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(raw+art.tobytes())


def build(before, output, native):
    roster_focus(native,output)
    receipt = {"bands":{}, "states":ROWS, "positions":POSITIONS, "face":FACE}
    for name, coords in POSITIONS.items():
        write_layout(before,output,name,coords)
    # R2 matched "tab" inside "selectable". Recompose the two controller
    # rows using the current blue waypoint emblem and the original row function.
    symbol = load(before/UI/(C+"waypoints/v2/waypointcurrent.sprite"))[1]
    for key in [*BANDS,*ROWS]:
        hd = []
        for low in (False,True):
            rel = UI/(key+(".lowend" if low else "")+".sprite")
            raw, atlas, fw, n = load(before/rel)
            assert n == len(ROWS.get(key,"N"))
            for idx in range(n):
                x = start(atlas.width,fw,n,idx)
                src = atlas.crop((x,0,x+fw,atlas.height))
                if not low:
                    if key in BANDS:
                        hd.append(lift_metal(src, key, receipt["bands"].setdefault(key,[])))
                    else:
                        if key.endswith(("waypointselectable","waypointunselectable")):
                            src = row(src, key.rsplit("/",1)[1], idx, symbol)
                        hd.append(waypoint(src, ROWS[key][idx]))
                frame = hd[idx].resize(src.size,RESAMPLE) if low else hd[idx]
                atlas.paste(frame,(x,0))
            dst = output/rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            pixels = atlas.tobytes()
            dst.write_bytes(raw[:40] + pixels + raw[40+len(pixels):])
    return receipt


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--native",type=Path,required=True)
    ap.add_argument("--before",type=Path,required=True)
    ap.add_argument("--out",type=Path,required=True)
    ap.add_argument("--report",type=Path,required=True)
    args = ap.parse_args()
    assert args.before.resolve()!=args.out.resolve()
    args.report.write_text(json.dumps(build(args.before,args.out,args.native),indent=2)+"\n",encoding="utf-8")
