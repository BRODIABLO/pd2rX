"""Writes (or checks) the Skill Previews window (BRODIABLO/Diablo#1806): the class choice and one scrolling page per
class under files/data/global/ui/layouts/skill-previews/, from skills.txt, skilldesc.txt, the English skill strings and
the clips on disk. A skill's clip is files/data/hd/global/ui/panel/pd2rx/skillpreviews/<*Id>.sprite with its
<*Id>.lowend.sprite twin; a skill without one shows its icon. Run it again after adding or removing a clip.

    py -3 tools/skill_previews/generate.py [--check] [--root <repository>]

--check fails when a page is out of date, a page names a missing sprite, a sprite's size does not match its header, or a
clip is not 400x224 with a half-size .lowend twin of as many frames.
"""
import argparse
import csv
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXCEL = "files/data/global/excel"
STRINGS = "files/data/local/lng/strings/skills.json"
LAYOUTS = "files/data/global/ui/layouts/skill-previews"
UI = "files/data/hd/global/ui"
CLIPS = "panel/pd2rx/skillpreviews"
PANEL = "PanelManager:{}Panel:skill-previews/{}"

# skills.txt charclass, class name, skill icon sheet (as skillstreepanelhd.json's skillButtonFile); the game's class order
CLASSES = (
    ("ama", "Amazon", "amazon\\AmSkillicon"),
    ("sor", "Sorceress", "Sorceress\\SoSkillicon"),
    ("nec", "Necromancer", "Necromancer\\NeSkillicon"),
    ("pal", "Paladin", "paladin\\PaSkillicon"),
    ("bar", "Barbarian", "Barbarian\\BaSkillicon"),
    ("dru", "Druid", "Druid\\DrSkillicon"),
    ("ass", "Assassin", "Assassin\\AsSkillicon"),
    ("war", "Warlock", "Warlock\\WaSkillicon"),
)

# Layout units (1080p shows half). The frame is the options screen's, 1950 wide (the approved prototype).
WIDTH = 1950
LIST_X, LIST_Y, LIST_W, LIST_H = 60, 180, 1790, 1400
CLIP_W, CLIP_H, CLIP_SCALE, FPS = 400, 224, 1.8, 12
CLIP_ROW, ICON_ROW = 424, 220
ICON_SIZE = 130
MEDIA_X = 40
TEXT_X = MEDIA_X + round(CLIP_W * CLIP_SCALE) + 50
TEXT_W = LIST_W - TEXT_X - 30

# SpA1 version -> bytes per pixel: 31 raw RGBA, 61 BC3
PIXEL_BYTES = {31: 4, 61: 1}
HEADER = struct.Struct("<4sHHIIIIIIII")


def table(root: Path, name: str) -> list[dict]:
    with open(root / EXCEL / name, encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def strings(root: Path) -> dict[str, str]:
    return {r["Key"]: r["enUS"] for r in json.loads((root / STRINGS).read_text("utf-8-sig"))}


def trees(root: Path) -> dict[str, list[dict]]:
    """Each class's tree skills, in tree order: the tabs left to right (SkillPage 3, 2, 1), then row, then column."""
    desc = {r["skilldesc"]: r for r in table(root, "skilldesc.txt")}
    out: dict[str, list] = {code: [] for code, _, _ in CLASSES}
    for skill in table(root, "skills.txt"):
        d = desc.get(skill["skilldesc"])
        if skill["charclass"] in out and d and d["SkillPage"] not in ("", "0"):
            order = (-int(d["SkillPage"]), int(d["SkillRow"]), int(d["SkillColumn"]))
            out[skill["charclass"]].append((order, {"id": int(skill["*Id"]), "name": d["str name"],
                                                    "short": d["str short"], "icon": int(d["IconCel"] or 0)}))
    return {code: [skill for _, skill in sorted(rows, key=lambda r: r[0])] for code, rows in out.items()}


def sentence(text: str) -> str:
    """The game's short skill line on one line, with a capital."""
    line = " ".join(text.split())
    return line[:1].upper() + line[1:]


def widget(kind: str, name: str, fields: dict, children: list | None = None) -> dict:
    w = {"type": kind, "name": name, "fields": fields}
    if children:
        w["children"] = children
    return w


def text(name: str, rect: dict, value: str, size: str, color: str) -> dict:
    return widget("TextBoxWidget", name, {"rect": rect, "text": value, "style": {
        "pointSize": size, "fontColor": color, "alignment": {"h": "left", "v": "top"}, "options": {"lineWrap": True}}})


def panel(name: str, priority: int, title: str, body: list) -> dict:
    close = {"rect": {"x": 1868, "y": 8}, "filename": "panel/pd2rx/lightning/settings/close", "hoveredFrame": 3,
             "onClickMessage": PANEL.format("Close", name), "tooltipString": "@strClose",
             "sound": "cursor_close_window_hd", "acceptsEscKeyEverywhere": True}
    return widget("Panel", f"skill-previews/{name}", {"priority": priority, "fitToParent": True}, [
        widget("RectangleWidget", "Background", {"fitToScreen": True, "color": [0.0, 0.0, 0.0, 0.7]}, [
            widget("ClickCatcherWidget", "catcher", {"fitToParent": True}),
            widget("Widget", "Anchor", {"anchor": {"x": 0.5, "y": 0.5}, "rect": "$SettingsPanelAnchorRect"}, [
                widget("ImageWidget", "Background", {"filename": "\\PANEL\\Options\\FrontEndOptionsBG"}),
                widget("TextBoxWidget", "Title", {"rect": {"x": 0, "y": 45, "width": WIDTH, "height": 103},
                                                  "text": title, "style": "$StyleTitleBlock"}),
                widget("ButtonWidget", "CloseButton", close)] + body)])])


def classes_page() -> dict:
    buttons = []
    for i, (_, label, _) in enumerate(CLASSES):
        column, row = divmod(i, 4)
        buttons.append(widget("ButtonWidget", label, {
            "rect": {"x": 315 + column * 789, "y": 420 + row * 220},
            "filename": "panel/pd2rx/lightning/settings/modalbutton", "hoveredFrame": 2, "pressedFrame": 1,
            "textString": label, "pointSize": "$LargeFontSize", "textColor": "$FontColorGoldYellow",
            "sound": "cursor_button_click", "onClickMessage": PANEL.format("Open", label.lower())}))
    return panel("classes", 9002, "Skill Previews", buttons)


def skill_row(i: int, y: int, skill: dict, icons: str, short: str, clip: bool) -> dict:
    height = CLIP_ROW if clip else ICON_ROW
    if clip:
        media = widget("AnimatedImageWidget", f"Clip{i}", {
            "filename": f"{CLIPS}/{skill['id']}", "rect": {"x": MEDIA_X, "y": 10, "scale": CLIP_SCALE}, "fps": FPS})
    else:
        media = widget("ImageWidget", f"Icon{i}", {
            "filename": "Spells\\" + icons, "frame": skill["icon"],
            "rect": {"x": MEDIA_X + (round(CLIP_W * CLIP_SCALE) - ICON_SIZE) // 2, "y": 20}})
    return widget("Widget", f"Skill{i}", {"rect": {"x": 0, "y": y, "width": LIST_W, "height": height}}, [
        media,
        text(f"Name{i}", {"x": TEXT_X, "y": 30, "width": TEXT_W, "height": 60}, "@" + skill["name"],
             "$XLargeFontSize", "$FontColorGoldYellow"),
        text(f"Desc{i}", {"x": TEXT_X, "y": 100, "width": TEXT_W, "height": height - 100}, sentence(short),
             "$MediumFontSize", "$FontColorWhite")])


def class_page(label: str, icons: str, skills: list, short: dict, clips: set) -> dict:
    rows, y = [], 0
    for i, skill in enumerate(skills):
        clip = skill["id"] in clips
        rows.append(skill_row(i, y, skill, icons, short[skill["short"]], clip))
        y += CLIP_ROW if clip else ICON_ROW
    scroll = [
        widget("ScrollControllerWidget", "Scroll", {
            "rect": {"x": LIST_X + LIST_W + 30, "y": LIST_Y + 10, "width": 26, "height": LIST_H - 20},
            "upArrowFilepath": "FrontEnd\\HD\\Final\\FrontEnd_ScrollUpBtn",
            "downArrowFilepath": "FrontEnd\\HD\\Final\\FrontEnd_ScrollDownBtn",
            "barFilepath": "PauseMenu\\VerticalIndicator", "viewName": "List",
            "wheelScrollSound": "cursor_scroll_hd", "buttonScrollSound": "cursor_scroll_hd"}),
        widget("ScrollViewWidget", "List", {
            "rect": {"x": LIST_X, "y": LIST_Y, "width": LIST_W, "height": LIST_H}, "scrollControllerName": "Scroll",
            "clipChildrenDraw": True}, [
            widget("Widget", "Content", {"rect": {"x": 0, "y": 0, "width": LIST_W, "height": y}}, rows)])]
    return panel(label.lower(), 9003, f"Skill Previews - {label}", scroll)


def sprite_error(path: Path) -> str | None:
    """Why the file's size does not match its SpA1 header, or None."""
    data = path.read_bytes()
    if len(data) < HEADER.size or data[:4] != b"SpA1":
        return "not an SpA1 sprite"
    _, version, frame_w, width, height, _, frames, _, _, size, _ = HEADER.unpack_from(data)
    if version not in PIXEL_BYTES:
        return f"sprite version {version}"
    if frame_w * frames != width or width > 16384:
        return f"{frames} frames of {frame_w} do not make a strip of {width}"
    if size != width * height * PIXEL_BYTES[version] or len(data) != HEADER.size + size:
        return f"{len(data) - HEADER.size} bytes of pixels, header says {size} for {width}x{height}"
    return None


def pair_error(clip: Path, twin: Path) -> str | None:
    """Why the pair is not a clip of CLIP_W x CLIP_H a frame with a half-size twin of as many frames, or None."""
    sizes = []
    for path in (clip, twin):
        _, _, frame_w, _, height, _, frames = HEADER.unpack_from(path.read_bytes())[:7]
        sizes.append((frame_w, height, frames))
    (width, height, frames), small = sizes
    if (width, height) != (CLIP_W, CLIP_H):
        return f"a frame is {width}x{height}, not {CLIP_W}x{CLIP_H}"
    if small != (CLIP_W // 2, CLIP_H // 2, frames):
        return (f"{twin.name} is {small[2]} frames of {small[0]}x{small[1]}, "
                f"not {frames} of {CLIP_W // 2}x{CLIP_H // 2}")
    return None


def clip_ids(root: Path) -> set[int]:
    return {int(p.stem) for p in (root / UI / CLIPS).glob("*.sprite") if p.stem.isdigit()}


def pages(root: Path) -> dict[str, str]:
    """File name -> content of every generated layout."""
    skills, english, clips = trees(root), strings(root), clip_ids(root)
    built = {"classeshd.json": classes_page()}
    for code, label, icons in CLASSES:
        built[f"{label.lower()}hd.json"] = class_page(label, icons, skills[code], english, clips)
    head = "// Generated by tools/skill_previews/generate.py (BRODIABLO/Diablo#1806): edit it, not this file.\n"
    return {name: head + json.dumps(body, indent=1) + "\n" for name, body in built.items()}


def named_clips(node):
    if node.get("type") == "AnimatedImageWidget":
        yield node["fields"]["filename"]
    for child in node.get("children", []):
        yield from named_clips(child)


def check(root: Path) -> list[str]:
    want, problems = pages(root), []
    folder = root / LAYOUTS
    have = {p.name: p.read_bytes().decode("utf-8").replace("\r\n", "\n") for p in folder.glob("*.json")}
    for name in sorted(want.keys() | have.keys()):
        if want.get(name) != have.get(name):
            problems.append(f"{LAYOUTS}/{name} is out of date, run tools/skill_previews/generate.py")
    for name, content in sorted(have.items()):
        body = json.loads("\n".join(line for line in content.split("\n") if not line.startswith("//")))
        for clip in named_clips(body):
            for suffix in (".sprite", ".lowend.sprite"):
                if not (root / UI / (clip + suffix)).is_file():
                    problems.append(f"{name} names a missing sprite: {UI}/{clip}{suffix}")
    tree = {skill["id"] for skills in trees(root).values() for skill in skills}
    for path in sorted((root / UI / CLIPS).glob("*.sprite")):
        key = path.name.removesuffix(".sprite").removesuffix(".lowend")
        if not key.isdigit() or int(key) not in tree:
            problems.append(f"{UI}/{CLIPS}/{path.name}: not the *Id of a tree skill")
        twin = path.with_name(key + (".sprite" if path.name.endswith(".lowend.sprite") else ".lowend.sprite"))
        if not twin.is_file():
            problems.append(f"{UI}/{CLIPS}/{path.name} has no {twin.name}")
        error = sprite_error(path)
        if error:
            problems.append(f"{UI}/{CLIPS}/{path.name}: {error}")
        elif not path.name.endswith(".lowend.sprite") and twin.is_file() and not sprite_error(twin):
            error = pair_error(path, twin)
            if error:
                problems.append(f"{UI}/{CLIPS}/{path.name}: {error}")
    return problems


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--root", type=Path, default=ROOT)
    args = parser.parse_args(argv)
    if args.check:
        problems = check(args.root)
        print("\n".join(problems) if problems else "skill previews are up to date")
        return 1 if problems else 0
    folder = args.root / LAYOUTS
    folder.mkdir(parents=True, exist_ok=True)
    built = pages(args.root)
    for old in folder.glob("*.json"):
        if old.name not in built:
            old.unlink()
    for name, content in built.items():
        (folder / name).write_bytes(content.encode("utf-8"))
    print(f"wrote {len(built)} layouts to {LAYOUTS}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
