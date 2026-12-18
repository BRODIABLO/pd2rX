"""Offline Pass 3 control verification, standard library only.

Run from the worktree root or pass --root <staging> --fallback <checkout>.
"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import struct

from verify_options import jsonc, widgets

UI = Path("files/data/hd/global/ui")
LAY = Path("files/data/global/ui/layouts")
REPORT = Path("pd2rx/docs/lightning-ui/pass3/buttons.json")
LOCAL = "panel/pd2rx/lightning/"
SET = LOCAL+"settings/"
FE = "frontend/hd/final/frontend_"


def norm(name):
    return name.replace("\\", "/").lower().lstrip("/")


def verify(root, fallback=None):
    def path(p):
        return fallback/p if fallback and not (root/p).exists() else root/p

    def layout(name):
        return jsonc(path(LAY/(name+"hd.json")))

    report = json.loads((root/REPORT).read_bytes())
    controls = report["controls"]
    donor = report["donor"]
    assert donor["icon_pairs"] == 259 and len(donor["sources"]) == 26
    assert donor["selected"] == [160, 113, 56, 29] and donor["inactive"] == [0, 0, 0, 88]
    for name, expected in donor["sources"].items():
        data = path(Path(name)).read_bytes()
        assert sha256(data).hexdigest() == expected, name
    for prefix in ("", "controller/"):
        f = layout(prefix+"skillstreepanel")["fields"]
        if not prefix:
            assert f["hoverButtonTint"] == dict(r=1.5, g=1.447, b=1.335, a=1.5)
        for key in ("skillButtonFile", "skillBackgroundFile"):
            assert len(f[key]) == 8
            for value in f[key]:
                assert (UI/(norm(value)+".sprite")).as_posix() in donor["sources"]
    profile = layout("_profile")
    for side in ("Left", "Right"):
        entry = profile[f"SettingsSlider{side}ButtonFields"]
        assert norm(entry["filename"]) == f"pausemenu/{side.lower()}arrow" and entry["hoveredFrame"] == 3
    for side in ("Up", "Down"):
        entry = profile[f"SettingsNumeric{side}ButtonFields"]
        assert norm(entry["filename"]) == FE+"scroll"+side.lower()+"btn"
        assert (entry["hoveredFrame"], entry["disabledFrame"]) == (3, 2)
    for name in ("Slider", "DropDown", "Toggle", "NumInput", "Carousel"):
        focus = norm(profile[f"Options{name}FocusIndicatorFilename"])
        assert controls[focus]["order"] == ["F"]

    # Check the consumer's own layout, not just the shape of the generated art.
    for owner, widget, action, expected, h, d in (
        ("characterselectpanel", "CreateCharacter", "FrontEndNavigation:ToCharacterCreate", "ProjectMenu/Create", 2, 1),
        ("characterselectpanel", "DeleteCharacter", "CharacterSelect:ShowDeleteCharacterModal", FE+"delete", 2, 3),
        ("characterselectpanel", "ConvertCharacter", "CharacterSelect:ShowConvertCharacterModal", FE+"convert", 2, 3),
        ("mainmenupanel", "TCP", "PanelManager:OpenPanel:D2RLoaderMultiplayerPanel", "ProjectMenu/Shop_Button", 1, 0),
        ("mainmenupanel", "D2RLoaderSettingsButton", "PanelManager:OpenPanel:D2RLoaderSettingsPanel", FE+"d2rloader_cog", 2, 3),
    ):
        fields = next(w["fields"] for w in widgets(layout(owner)) if w["name"] == widget)
        assert fields["onClickMessage"] == action and norm(fields["filename"]) == norm(expected)
        assert (fields["hoveredFrame"], fields["disabledFrame"]) == (h, d)
        order = controls[expected]["order"]
        assert order[h] == "H" and order[d] == ("N" if d == 0 else "D")
        if d == 0:
            assert fields["pressedFrame"] == 2 and order[2] == "P" and fields["disabledTint"][0] < .5

    cos = [w for w in widgets(layout("playerinventoryoriginallayout")) if w["name"].startswith("CosmeticsTab")]
    assert len(cos) == 4
    for widget in cos:
        f = widget["fields"]
        assert f["filename"] == LOCAL+"cosmetics_tab" and f["visible"] is False
        idx = [f[k+"Frame"] for k in ("normal", "hovered", "pressed", "disabled")]
        assert idx == ([2]*4 if widget["name"].endswith("On") else [0, 1, 2, 0])
        assert f["onClickMessage"].startswith("PanelManager:OpenPanel:core-rules/Cosmetics/")
    for owner in ("playerinventoryoriginallayout", "controller/playerinventoryoriginallayout"):
        locks = [w["fields"] for w in widgets(layout(owner)) if isinstance(w.get("fields"), dict)
                 and norm(w["fields"].get("filename", "")) == "panel/pd2r/inventory_lock"
                 and "pressedFrame" in w["fields"]]
        expected = {(0, 1), (2, 3)}
        if owner.startswith("controller/"):
            expected = {(0, 1)}
            overlay = next(w["fields"] for w in widgets(layout(owner)) if w["name"] == "InventoryLockOnArt")
            assert overlay["frame"] == 2 and overlay["visible"] is False
        assert {(f["normalFrame"], f["pressedFrame"]) for f in locks} == expected
        assert all(f["hoveredFrame"] == f["disabledFrame"] == f["normalFrame"] for f in locks)
    orders = {
        "panel/pd2r/inventory_lock": "N P S SP", SET+"tabs": "S N - -", SET+"check": "N P D H S SP SH",
        "panel/chronicle/chronicle_tabs": "N S", "panel/chronicle/btn_collapse": "N H P D S SH SP D",
        "panel/party/pvp": "S SP D SH N P H", "panel/party/squelch": "N P D H S SP SH",
        "panel/waypoints/waypoints_tab": "S N", "controller/panel/waypoints/v2/waypointstab": "S N",
        SET+"small": "N P D H", FE+"d2rloader_notifications": "N H P D",
    }
    for key, order in orders.items():
        assert controls[key]["order"] == order.split(), key

    cells = 0
    for key, row in controls.items():
        assert row["family"] and row["route"] and set(row["order"]) <= set(report["legend"])
        for quality, suffix in (("hd", ".sprite"), ("lowend", ".lowend.sprite")):
            metadata = row[quality]
            raw = (root/UI/(key+suffix)).read_bytes()
            magic, version, fw, width, height, _, count, _, _, _, _ = struct.unpack_from("<4sHH8I", raw)
            assert magic in (b"SpA1", b"SPa1") and version == 31 and len(raw) == 40+4*width*height
            assert count == len(row["order"]) and [fw, height] == metadata["size"] and fw*count <= width
            assert sha256(raw).hexdigest() == metadata["after"] != metadata["before"], key
            assert sha256(raw[43::4]).hexdigest() == metadata["alpha"] and any(raw[43::4]), key
            cells += count
            if row["kind"] == "focus":
                assert row["order"] == ["F"]
            if row["kind"] not in ("action", "tab", "decorated", "check"):
                continue
            # Independent contrast check that accounts for the nonuniform order.
            levels = {}
            for i, state in enumerate(row["order"]):
                x = round((width-fw)*i/max(count-1, 1))
                total = 0
                for y in range(height):
                    start = 40 + 4*(y*width+x)
                    total += sum(raw[start:start+fw*4:4])
                levels[state] = total
            if "S" in levels:
                assert levels["S"] > levels["N"], key
            if "D" in levels:
                assert levels["D"] < levels["N"], key
            if "P" in levels:
                assert levels["H"] > levels["P"] > levels["N"], key
            if "SH" in levels:
                assert levels["SH"] > levels["S"] > levels["SP"], key
    print(f"PASS {len(controls)} HD/lowend control pairs, {cells} cells, 26 skill sources and separate focus masks")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path.cwd())
    parser.add_argument("--fallback", type=Path)
    verify(**vars(parser.parse_args()))

