"""Pass 6 control checks. Run in the worktree or use --root <stage> --fallback <Pass3>."""
import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
from masters import source as master_source
import struct

from verify_options import jsonc, widgets

UI = Path("files/data/hd/global/ui")
LAYOUT = Path("files/data/global/ui/layouts")
SET = "panel/pd2rx/lightning/settings/"
PREVIOUS = Path("pd2rx/docs/lightning-ui/pass3/buttons.json")
RECEIPT = Path("pd2rx/docs/lightning-ui/pass6/buttons.json")


def digest(raw):
    return sha256(raw).hexdigest()


def check_tab(raw, meta, order):
    """Check every cell, even historical Options alternates, after actual export."""
    fw, width, h, _, count = struct.unpack_from("<4sHH8I", raw)[2:7]
    left, top, right, bottom = meta["face"]
    assert 0 <= left < right <= fw and 0 <= top < bottom <= h
    # Outside the complete visible rectangle there is nowhere for a socket,
    # mount, old jewel or residual glow to survive, including atlas gutters.
    alpha = raw[43::4]
    assert alpha.count(255) == (right-left)*(bottom-top)*count
    assert alpha.count(0)+alpha.count(255) == len(alpha)
    for i, state in enumerate(order):
        start = round((width-fw)*i/max(1, count-1))
        peak = 0
        for y in range(top, bottom):
            a = 40+4*(y*width+start+left)
            row = raw[a:a+4*(right-left)]
            assert min(row[3::4]) == 255
            assert all(b <= r+10 for r, b in zip(row[::4], row[2::4]))
            edge = row[::4] if y in (top, bottom-1) else (row[0], row[-4])
            assert min(edge) >= 28, (state, i, y)
            if top+5 < y < bottom-4:
                # Ignore the category inlay at the left, and all four corners.
                peak = max(peak, max(row[120:-80:4]))
        if state == "selected":
            assert peak > 110, (state, peak)
        if state in ("normal", "disabled"):
            assert peak < 60, (state, peak)


def check_layouts(path, report):
    def layout(owner):
        return jsonc(path(LAYOUT/(owner+"hd.json")))

    def fields(owner, name):
        return next(w["fields"] for w in widgets(layout(owner)) if w.get("name") == name)

    def key(v):
        return v.lower().replace("\\", "/")

    controls = report["controls"]
    for owner, widget, alias, n, active, action in (
        ("settingspanel", "OptionsTabs", SET+"tabs", 4, 0, "SettingsPanelMessage:CheckChanges:"),
        ("chroniclepanel", "ChronicleTabs", "panel/chronicle/chronicle_tabs", 3, 1,
         "ChroniclePanelMessage:ToggleChildPanel:"),
    ):
        f = fields(owner, widget)
        assert f["tabCount"] == n and key(f["filename"]) == alias
        assert f["activeFrames"] == [active]*n and f["inactiveFrames"] == [1-active]*n
        assert controls[alias]["order"][active] == "selected" and controls[alias]["order"][1-active] == "normal"
        assert len(f["textStrings"]) == len(f["tabMessages"]) == n
        assert all(m.startswith(action) for m in f["tabMessages"])
    assert "filename" not in fields("controller/settingspanel", "OptionsTabs")
    assert fields("settingspanel", "OptionsTabs")["textStrings"] == [
        "@OptionsMenuVideo", "@Audio", "@Gameplay", "@Controls"]
    assert controls[SET+"tabs"]["order"] == ["selected", "normal", "unused", "unused"]
    assert controls["controller/panel/vendor/v2/vendortabs"]["frame"] == "thin C"
    assert controls["panel/chronicle/slot_reward"]["kind"] == "card"
    assert controls["panel/pd2rx/lightning/cosmetics_tab"]["order"] == ["normal", "hover", "selected"]
    assert controls["panel/pd2r/inventory_lock"]["order"] == ["normal", "pressed", "selected", "selected_pressed"]
    for label, x in (("Inventory", 262), ("Cosmetics", 592)):
        for overlay in ("", "On"):
            f = fields("playerinventoryoriginallayout", "CosmeticsTab"+label+overlay)
            assert f["filename"] == "panel/pd2rx/lightning/cosmetics_tab" and not f["visible"]
            assert (f["rect"]["x"], f["rect"]["y"]) == (x, 70)
            assert [f[name+"Frame"] for name in ("normal", "hovered", "pressed", "disabled")] == (
                [2]*4 if overlay else [0, 1, 2, 0])
    for prefix in ("", "controller/"):
        for i in range(3):
            alias = prefix+"core-rules/CosmeticsPanel"
            base = fields(alias, "PadCat"+str(i))
            overlay = fields(alias, "PadCat"+str(i)+"On")
            assert key(base["filename"]) == key(overlay["filename"]) == "panel/chronicle/chronicle_tabs"
            assert base["normalFrame"] == 0 and base["pressedFrame"] == overlay["frame"] == 1
            assert base["rect"] == overlay["rect"] and not overlay["visible"]

    profile = layout("_profile")
    assert key(profile["SettingsSliderBackground"]["filename"]) == "pausemenu/horizontalscroll"
    for name in ("Slider", "DropDown", "Toggle", "NumInput", "Carousel"):
        alias = key(profile[f"Options{name}FocusIndicatorFilename"])
        assert controls[alias]["kind"] == "focus"
    for k in ("Left", "Right"):
        row = profile["SettingsSlider"+k+"ButtonFields"]
        assert key(row["filename"]) == "pausemenu/"+k.lower()+"arrow" and row["hoveredFrame"] == 3
        assert controls["frontend/hd/frontend_bracket"+k.lower()]["order"] == ["normal", "pressed", "disabled", "hover"]
    for k in ("Up", "Down"):
        row = profile["SettingsNumeric"+k+"ButtonFields"]
        assert row["hoveredFrame"] == 3 and row["disabledFrame"] == 2 and row["repeatDelayMS"] == 100
        assert controls[key(row["filename"])]["order"] == ["normal", "pressed", "disabled", "hover"]
    assert controls[SET+"check"]["order"] == [
        "normal", "pressed", "disabled", "hover", "selected", "selected_pressed", "selected_hover"]
    total = Counter()
    for owner, expected in report["options"].items():
        counts = Counter(w.get("type") for w in widgets(layout(owner)))
        assert all(counts[k] == v for k, v in expected.items())
        total.update(counts)
    assert [total[k] for k in ("SettingsSliderWidget", "CarouselWidget", "DropdownListWidget",
                               "ToggleButtonWidget", "ScrollControllerWidget")] == [21, 27, 6, 37, 4]


def verify(root, fallback=None):
    def path(p):
        current = master_source(root, p)
        return fallback/p if fallback and not current.exists() else current

    report = json.loads((root/RECEIPT).read_bytes())
    baseline = path(PREVIOUS).read_bytes()
    assert digest(baseline) == report["source_sha256"]
    previous = json.loads(baseline)["controls"]
    check_layouts(path, report)
    changed = cells = tabs = 0
    for key, row in report["controls"].items():
        if "frame" in row:
            tabs += 1
        for quality, ext in (("hd", ".sprite"), ("lowend", ".lowend.sprite")):
            meta = row[quality]
            raw = path(UI/(key+ext)).read_bytes()
            fw, width, h, _, count = struct.unpack_from("<4sHH8I", raw)[2:7]
            assert len(raw) == 40+width*h*4 and count == len(row["order"])
            assert raw[:40].hex() == meta["header"] and [fw, h] == meta["size"]
            assert digest(raw) == meta["after"] and digest(raw[43::4]) == meta["alpha"], key
            if key in previous:
                prior = previous[key][quality]
                assert meta["before"] == prior["after"]
                if "frame" not in row:
                    assert prior["alpha"] == meta["alpha"]
            if "frame" in row:
                assert meta["changed"] == list(range(count))
                check_tab(raw, meta, row["order"])
            else:
                assert all(row["order"][i] not in ("normal", "disabled", "unused", "focus") for i in meta["changed"])
            if row["kind"] == "focus" or key.endswith("_center"):
                assert not meta["changed"]
            if row["kind"] == "check":
                assert meta["changed"] == [1, 3, 4, 5, 6]
            if row["kind"] == "action":
                assert {row["order"][i] for i in meta["changed"]} == {"hover", "pressed"}
            assert bool(meta["changed"]) == (meta["before"] != meta["after"])
            changed += bool(meta["changed"])
            cells += count
    assert (len(report["controls"]), tabs, cells) == (109, 8, 710)
    print(f"PASS {tabs} C navigation sheets, {changed} changed files, {cells} audited cells and Options bindings")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path.cwd())
    parser.add_argument("--fallback", type=Path)
    verify(**vars(parser.parse_args()))

