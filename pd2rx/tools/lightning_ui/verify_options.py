"""Offline checks for effective Options controls and the shared confirmation.

Run from a worktree root after generation. No CASC, game or SDK needed.
"""
import argparse
import hashlib
import json
from pathlib import Path
from masters import source as master_source
import re
import struct


UI = Path("files/data/hd/global/ui")
LAY = Path("files/data/global/ui/layouts")
SET = "panel/pd2rx/lightning/settings/"
MODAL = "ProjectMenu/ConfirmBG_"
EXT = (".sprite", ".lowend.sprite")


def jsonc(p):
    # Preserve quoted strings, including paths and embedded punctuation.
    token = re.compile(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', re.S)
    text = token.sub(lambda match: match[0] if match[0].startswith('"') else "", p.read_text(encoding="utf-8-sig"))
    return json.loads(re.sub(r",(\s*[}\]])", r"\1", text))


def widgets(n):
    yield n
    for child in n.get("children", []):
        yield from widgets(child)


def signature(path):
    raw = path.read_bytes()
    magic, version, fw, w, h, _, n, _, _, size, fmt = struct.unpack("<4sHH8I", raw[:40])
    assert (magic, version) == (b"SpA1", 31) and len(raw) == 40+w*h*4
    assert (size, fmt) in ((0, 0), (w*h*4, 4))
    assert 0 < fw*n <= w
    states = set()
    for i in range(n):
        x = round((w-fw)*i / max(n-1, 1))
        digest = hashlib.sha256()
        for row in range(h):
            start = 40 + 4*(w*row+x)
            digest.update(raw[start:start+4*fw])
        states.add(digest.digest())
    assert len(states) == n, path
    return fw, h, n, raw


def verify(root, fallback=None, *, helper=None):
    def path(p):
        current = master_source(root, p)
        return fallback/p if fallback and not current.exists() else current

    def art(key, ext):
        return path(UI/(key+ext))

    frame = jsonc(path(LAY/"confirmationmodalhd.json"))["children"][0]
    nodes = list(widgets(frame))
    assert [w["name"] for w in nodes if w["type"] == "TextBoxWidget"] == ["Prompt"]
    assert all(w["name"] != "QuitReference" for w in nodes)
    f = {n["name"]:n["fields"] for n in nodes}
    assert f["Frame"]["filename"] == MODAL+"R"
    assert f["Prompt"] == {"rect":{"x":78, "y":85, "width":1076, "height":170},
                            "style":"$StyleModalDialogDescription"}
    assert f["QuitIllustration"]["visible"] is False and "filename" not in f["QuitIllustration"]
    for name in ("Confirm", "Dismiss"):
        action = f[name]
        assert action["onClickMessage"] == "ModalMessage:"+name
        assert action["filename"] == SET+"modalbutton"
        assert not {"textString", "pointSize", "text"} & action.keys()
        assert action["text/style"] in ("$StyleFEButtonText", "$StyleFEMultiLineButtonText")
    rect = f["Confirm"]["rect"]
    assert rect["x"] + 531 < f["Dismiss"]["rect"]["x"] <= 1245 - 531
    assert rect["y"] == f["Dismiss"]["rect"]["y"] and rect["y"] > 142+176
    source = path(Path("pd2rx/companions/exit-art/exit.cpp")).read_bytes()
    for payload in (source,) if helper is None else (source, helper.read_bytes()):
        assert b"d2r:QuitGameConfirmation" in payload and b"QuitReference" not in payload
        assert b"ProjectMenu/QuitDemon" in payload

    profile = jsonc(path(LAY/"_profilehd.json"))
    used = set()
    expected = {}
    values = {}
    for name in ("settingspanelhd", "controller/settingspanelhd", "gameplayoptionspanelhd",
                 "soundoptionspanelhd", "videooptionspanelhd", "keybindingmenuhd", "colorblindcalibrationpanelhd",
                 "screenspacecalibrationpanelhd", "aa-settings-host/lootfilterhd"):
        layout = jsonc(path(LAY/(name+".json")))
        for node in widgets(layout):
            fields = node.get("fields", {})
            if isinstance(fields, str):
                fields = profile[fields[1:]]
            kind = node["type"]
            values[kind] = values.get(kind, 0)+1
            if kind == "ToggleButtonWidget":
                assert fields["filename"] == SET+"check"
                for slot, state in enumerate(("untoggledFrame", "untoggledPressedFrame", "untoggledDisabledFrame",
                                              "untoggledHoveredFrame", "toggledFrame", "toggledPressedFrame",
                                              "toggledHoveredFrame")):
                    assert fields.get(state, slot) == slot, node["name"]
            if kind == "SettingsSliderWidget":
                assert fields["indicatorFilepath"] == "PauseMenu\\HorizontalIndicator"
            if node["name"] in ("SettingsBackground", "LootFilterBackground") and name != "controller/settingspanelhd":
                assert fields["filename"] == SET+"innerclear"
            for key, v in fields.items():
                if key.lower().endswith(("filename", "filepath")):
                    v = profile[v[1:]] if v.startswith("$") else v
                    used.add(v.lower().replace(chr(92), "/").lstrip("/"))

    # Trace implicit and inherited assets alongside explicit layout filenames.
    for name in ("SettingsSliderBackground", "SettingsSliderLeftButtonFields", "SettingsSliderRightButtonFields",
                 "SettingsNumericUpButtonFields", "SettingsNumericDownButtonFields"):
        used.add(profile[name]["filename"].lower().replace(chr(92), "/"))
    used.update([profile["SettingsNumericBackgroundImage"].lower(), profile["OptionsNumInputFocusIndicatorFilename"].lower()])
    for k in ("left", "right"):
        expected["frontend/hd/frontend_bracket"+k] = 4
        expected["pausemenu/"+k+"arrow"] = 4
    for base in ("dropdownbutton", "dropdownbutton_large", "dropdowntile"):
        for end in ("left", "right", "center"):
            expected[f"panel/{base}_{end}"] = 4
    expected.update({SET+k:4 for k in ("action", "calibration", "close", "small", "tabs", "modalbutton")})
    expected[SET+"check"] = 7
    expected.update({MODAL+k:4 for k in ("Yes", "No")})
    expected[MODAL+"R"] = 1
    expected["d2rloader/controller/pauseoptionsbg"] = 1
    expected["controller/panel/options/panel_options_bg"] = 1
    expected["controller/hoverimages/modalbutton_hover"] = 1
    expected["frontend/hd/final/frontend_scrollindicator"] = 1
    for key in ("up", "down"):
        expected["frontend/hd/final/frontend_scroll"+key+"btn"] = 4
    # Calibration targets and the live advanced-color memory readout retain
    # native colors because they carry information, not UI chrome.
    used -= {"frontend/hd/hdr_calibration", "frontend/hd/final/positioncalibrationcorners",
             "menu/options_vram_bar", "menu/options_vram_bar_fill_gray"}
    for key in used:
        expected.setdefault(key, 1)
    total = 0
    for key, n in expected.items():
        for ext in EXT:
            fw, h, actual, raw = signature(art(key, ext))
            assert actual == n, key
            total += actual
            if key == SET+"innerclear":
                assert not any(raw[43::4])
            if key == SET+"modalbutton":
                assert (fw, h) == ((531, 102) if ext == EXT[0] else (265, 51))
    for ext in EXT:
        # The historical YES and NO atlases have different widths. Both must
        # have no text masks and a dark stone field inside each button.
        for key in ("Yes", "No"):
            fw, h, n, raw = signature(art(MODAL+key, ext))
            assert min(raw[43::4]) == 255
            for i in range(n):
                for y in range(14, h-14):
                    start = 40 + ((y*n+i)*fw+14)*4
                    assert max(raw[start:start+4*(fw-28):4]) < 100
        assert art("panel/options/frontendoptionsbg", ext).read_bytes()[40:] == art(SET+"padbackground", ext).read_bytes()[40:]
        assert signature(art("ProjectMenu/QuitDemon", ext))[:3] == ((504, 176, 1) if ext == EXT[0] else (252, 88, 1))
    print(f"PASS single-prompt layout, live captions, {2*len(expected)} HD/lowend atlases, {total} states")
    print({k:values[k] for k in ("SettingsSliderWidget", "CarouselWidget", "DropdownListWidget", "ToggleButtonWidget", "ScrollControllerWidget")})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path.cwd())
    parser.add_argument("--fallback", type=Path)
    args = parser.parse_args()
    verify(args.root, args.fallback)
