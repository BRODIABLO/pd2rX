"""Regenerate the options and modal skins using pre-pass-2 inputs and native CASC extracts.

Inputs are read-only. The native root contains hd/global/ui from CASC, preserving
the files named by native_keys(). The SDK companion is built independently.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from PIL import Image, ImageEnhance, ImageOps
import numpy as np

from r2 import panel, stone

UI = Path("files/data/hd/global/ui")
LAYOUTS = Path("files/data/global/ui/layouts")
SET = "panel/pd2rx/lightning/settings/"
MODAL = "ProjectMenu/ConfirmBG_"
INNER = "controller/panel/options/panel_options_bg"
FRONT = "panel/options/frontendoptionsbg"
PAUSE = "d2rloader/controller/pauseoptionsbg"
BUTTON = "panel/modals/modalbutton"
LOOT = "aa-settings-host/lootfilterhd.json"
QUALITIES = (".sprite", ".lowend.sprite")
TAB = SET + "tabs"
CHECK = SET + "check"
BTN = SET + "modalbutton"
CLEAR = SET + "innerclear"


def native_keys():
    # Carousel and dropdown widgets load these names implicitly, independently
    # from the slider arrows resolved through SettingsSlider*ButtonFields.
    for side in ("left", "right"):
        yield "frontend/hd/frontend_bracket" + side
    for name in ("dropdownbutton", "dropdownbutton_large", "dropdowntile"):
        for side in ("left", "center", "right"):
            yield f"panel/{name}_{side}"
    for name in ("horizontalindicator", "horizontalscroll", "leftarrow", "rightarrow",
                 "verticalindicator", "verticalscroll", "verticalscroll_keymapping", "divider"):
        yield "pausemenu/" + name
    for name in ("scrollupbtn", "scrolldownbtn", "scrollindicator"):
        yield "frontend/hd/final/frontend_" + name
    for name in ("checkbox", "dropdown", "numericinput", "carousel", "slider",
                 "controller_vram", "modalbutton"):
        yield f"controller/hoverimages/{name}_hover"
    yield "lobby/creategame/numbercounterslot"


def sources():
    # Existing project assets provide original dimensions and atlas layout.
    # Use the uncropped native controls for relief, glyphs, jewels and masks.
    for key in (FRONT, INNER, PAUSE, MODAL+"R", MODAL+"Yes", MODAL+"No"):
        yield key, key, False
    for key in ("action", "calibration", "close", "small", "tabs", "padbackground"):
        yield SET+key, SET+key, False
    for key in native_keys():
        yield key, key, True
    yield SET+"smallfocus", "controller/hoverimages/frontendbuttonsmall_hover", True
    yield BTN, BUTTON, True
    yield CHECK, "lobby/creategame/creategame_advancedcheckbox", True
    yield CLEAR, INNER, False


def load(path):
    raw = path.read_bytes()
    magic, version, fw, w, h, _, n, _, _, size, fmt = struct.unpack("<4sHH8I", raw[:40])
    assert (magic, version) == (b"SpA1", 31) and len(raw) == 40+w*h*4, path
    assert (size, fmt) in ((0, 0), (w*h*4, 4)), path
    return raw, Image.frombytes("RGBA", (w, h), raw[40:]), fw, n


def bounds(width, fw, count, i):
    # Native files have different gutter sizes, sometimes odd at half resolution.
    x = round((width-fw)*i / max(count-1, 1))
    return x, x+fw


def bright(im, gain):
    return ImageEnhance.Brightness(im).enhance(gain)


def metal(im, gain=1.0, jewel=False):
    # Preserve every physical button, relief, glyph and focus glow in its native slot.
    # Map values to the same charcoal, antique-gold and ivory ramp.
    gray = im.convert("L")
    result = ImageOps.colorize(gray, "#080706", "#fff1cc", mid="#b99a65", midpoint=126)
    result = bright(result, gain).convert("RGBA")
    if jewel:
        r, g, b, _ = np.asarray(im).astype(np.int16).transpose(2, 0, 1)
        result.paste(im, mask=Image.fromarray(np.clip((b-r-4)*8, 0, 255).astype("uint8")))
    result.putalpha(im.getchannel("A"))
    return result


def dropdown(src, key):
    # The engine tiles the native middle and attaches two different end caps.
    # Use a position-independent dark field at all three joins. Keep the
    # button's actual indicator and the tile's native selected/disabled relief.
    a = np.asarray(src)
    l = np.asarray(src.convert("L"), dtype=np.float32)
    gold = np.asarray(metal(src, 1.05, jewel=True), dtype=np.float32)
    if "dropdowntile" in key:
        y = np.arange(src.height)[:, None]
        blend = np.where((y < 5) | (y >= src.height-5), .78, .44)
    else:
        blend = np.clip((l - 40)/35, 0, 1)
        if key.endswith("_right"):
            blend[:, -round(src.height*.93):] = 1
    # No pattern with a period of 4 or 13 pixels through the live label area.
    charcoal = np.stack((7+l*.22, 7+l*.20, 6+l*.17), axis=-1)
    gold[:, :, :3] = charcoal + blend[:, :, None]*(gold[:, :, :3] - charcoal)
    gold[:, :, 3] = a[:, :, 3]
    return Image.fromarray(gold.round().astype("uint8"))


def themed(src, key, fw, n):
    if key == CLEAR:
        # Preserve the inherited cursor bounds while showing one outer stone field.
        return Image.new("RGBA", src.size)
    if key in (FRONT, INNER, MODAL+"R", SET+"padbackground", PAUSE):
        return panel(src.size, 1/.94 if key == PAUSE else 1)
    if "hoverimages" in key or key == SET+"smallfocus":
        return metal(src, 1.12)
    if key.startswith("panel/dropdown"):
        return dropdown(src, key)
    if key.endswith(("verticalscroll", "verticalscroll_keymapping")):
        rail = panel(src.size, .25)
        rail.putalpha(src.getchannel("A"))
        return rail
    if key.endswith("horizontalscroll"):
        # Match the small end sockets to the track without changing the travel range.
        rail = panel(src.size, .33)
        art = metal(src, .98)
        mask = src.convert("L").point(lambda v: min(255, max(0, (v-42)*5)))
        rail.paste(art, mask=mask)
        rail.putalpha(src.getchannel("A"))
        return rail
    if key.endswith("divider"):
        return metal(src, 1.26)
    if key.endswith(("horizontalindicator", "verticalindicator", "scrollindicator")):
        return metal(src, 1.12)
    if key.endswith("numbercounterslot"):
        return metal(src, 1.10)

    # Rebuild each slot separately, without ever copying letter masks from
    # the legacy English Yes/No art. Native handlers supply the captions.
    blank = key in (MODAL+"Yes", MODAL+"No")
    result = Image.new("RGBA", src.size) if blank else metal(src)
    for i in range(n):
        x, end = bounds(src.width, fw, n, i)
        tile = src.crop((x, 0, end, src.height))
        if key == TAB:
            tab = bright(panel((fw, 108), .43), (1.62, .81, 1.93, 1.16)[i])
            # Native selected-tab jewel remains in the bottom skirt.
            state = Image.new("RGBA", tile.size)
            state.paste(tab)
            if i in (0, 2):
                box = fw//2-14, 100, fw//2+14, tile.height
                state.paste(tile.crop(box), box)
        elif key == CHECK:
            assert n == 7 and tile.size == (70, 66)
            state = bright(panel(tile.size, .36), (1.15, .84, .47, 1.75, 1.27, .84, 1.81)[i])
            if i >= 4:
                # Isolate the check from its actual checked frame. Preserve its
                # contour even on the brighter pressed and hover backgrounds.
                alpha = tile.convert("L").point(lambda v: min(255, max(0, (v-134)*5)))
                mask = Image.new("L", tile.size)
                box = 13, 14, 58, 51
                mask.paste(alpha.crop(box), box)
                state.paste(metal(tile, (1.12, .84, 1.10)[i-4]), mask=mask)
        elif key == SET+"close":
            state = metal(tile, (1.06, .87, .55, 1.18)[i])
        elif key.startswith(SET) or blank:
            state = bright(panel(tile.size, .45), (1.24, .76, .43, 1.80)[i])
        else:
            # Cycle, slider and numeric arrows use their own source states.
            state = metal(tile, (.97, .84, .59, 1.13)[i], jewel=True)
        result.paste(state, (x, 0))
    if not blank:
        result.putalpha(src.getchannel("A"))
    return result


def layouts(source, dest):
    # Render the stock operation-specific captions with native focus and click
    # handlers. Allow a full row for the two 531 x 102 buttons and pad legends.
    path = LAYOUTS/"confirmationmodalhd.json"
    modal = json.loads((source/path).read_bytes())
    frame = modal["children"][0]
    nodes = {n["name"]: n for n in frame["children"]}
    # Like ReMoDDeD, the demon shows on every confirmation from the layout alone; no plugin.
    frame["children"] = [nodes[k] for k in ("QuitIllustration", "ClickCatcher", "Prompt", "Confirm", "Dismiss")]
    nodes["QuitIllustration"]["fields"] = {"rect":{"x":370, "y":142}, "filename":"ProjectMenu/QuitDemon"}
    nodes["Prompt"]["fields"]["rect"] = {"x":84, "y":19, "width":1076, "height":119}
    for name, x, style in (("Confirm", 79, "$StyleFEButtonText"), ("Dismiss", 625, "$StyleFEMultiLineButtonText")):
        fields = nodes[name]["fields"]
        fields.pop("pointSize", None)
        fields.update({"rect":{"x":x,"y":323}, "filename":BTN, "text/style":style})
        assert fields["onClickMessage"] == "ModalMessage:"+name
    assert len([c for c in frame["children"] if c["type"] == "TextBoxWidget"]) == 1
    (dest/path).parent.mkdir(parents=True, exist_ok=True)
    (dest/path).write_bytes((json.dumps(modal, indent=2)+"\n").encode())
    # Preserve JSONC and all live input bindings byte-for-byte outside filenames.
    for name in ("settingspanelhd.json", LOOT):
        path = LAYOUTS/name
        data = (source/path).read_bytes()
        old = b"Controller/Panel/Options/Panel_Options_BG"
        assert old in data or CLEAR.encode() in data
        data = data.replace(old, CLEAR.encode())
        if name == LOOT:
            data = data.replace(rb"Lobby\\CreateGame\\CreateGame_AdvancedCheckbox", CHECK.encode())
            data = data.replace(rb"PANEL\\closebtn_4x", (SET+"close").encode())
            assert CHECK.encode() in data and (SET+"close").encode() in data
        (dest/path).parent.mkdir(parents=True, exist_ok=True)
        (dest/path).write_bytes(data)


def compile_assets(source, native, dest):
    result = {}
    for key, name, casc in sources():
        base = native/"hd/global/ui" if casc else source/UI
        hd = None
        for ext in QUALITIES:
            raw, src, fw, n = load(base/(name+ext))
            if hd is None:
                hd = themed(src, key, fw, n)
                hd_fw, hd_n = fw, n
                art = hd
            else:
                # Derive the lower resolution directly from the HD master. Use
                # native alpha below to keep exact masks and sprite gutters.
                assert hd_n == n
                art = hd.resize(src.size, Image.Resampling.LANCZOS)
                if n > 1:
                    # Filter each frame alone to keep adjacent states out of the
                    # exposed pixels, including atlases with one-pixel gutters.
                    for i in range(n):
                        a, b = bounds(hd.width, hd_fw, n, i)
                        x, end = bounds(src.width, fw, n, i)
                        tile = hd.crop((a, 0, b, hd.height))
                        art.paste(tile.resize((end-x, src.height), Image.Resampling.LANCZOS), (x, 0))
                if key not in (CLEAR, MODAL+"Yes", MODAL+"No"):
                    art.putalpha(src.getchannel("A"))
            output = raw[:40] + art.tobytes()
            assert len(output) == len(raw)
            path = UI/(key+ext)
            (dest/path).parent.mkdir(parents=True, exist_ok=True)
            (dest/path).write_bytes(output)
            states = []
            for i in range(n):
                x, end = bounds(art.width, fw, n, i)
                frame = art.crop((x, 0, end, art.height))
                states.append(hashlib.sha256(frame.tobytes()).hexdigest())
            assert len(set(states)) == n, path
            result[path.as_posix()] = {
                "source": ("CASC " if casc else "pre-R2 ")+name+ext,
                "original":hashlib.sha256(raw).hexdigest(),
                "sha256":hashlib.sha256(output).hexdigest(),
                "frame_width":fw, "atlas":src.size, "frames":n, "state_hashes":states,
            }
    layouts(source, dest)
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("source", "native", "dest", "report"):
        parser.add_argument("--"+arg, type=Path, required=True)
    args = parser.parse_args()
    files = compile_assets(args.source, args.native, args.dest)
    args.report.write_text(json.dumps(files, indent=2)+"\n", encoding="utf-8")
    print(f"Verified {len(files)} native Options/confirmation atlases and three effective layouts.")

