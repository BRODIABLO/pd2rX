"""Write the in-game wiki pages, their two frames and the optional Wiki button into a data folder."""

import json
import os
import re

from . import art, font, pages

LAYOUTS = "global/ui/layouts"
ART = "hd/global/ui/panel/pd2rx/wiki"
PAUSE = ("pauselayouthd.json", "pauselayoutgardenhd.json")
TABLE = '"name": "PauseTableExtra"'
LIMIT = 1000
ROW = "pd2rXWikiRow"


def widgets(node):
    return 1 + sum(widgets(child) for child in node.get("children", ()))


def put(path, data):
    """Replace the file, never write into it: a slot build hardlinks its data."""
    if path.is_file() and path.read_bytes() == data:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(path.name + ".tmp")
    temporary.write_bytes(data)
    os.replace(temporary, path)


def button_row(page, newline):
    """The row Skorbis Ingame Wiki adds to the pause menu (MIT, see NOTICE.md)."""
    row = {"type": "TableRowWidget", "name": ROW, "children": [{"type": "ButtonWidget", "name": "pd2rXWiki", "fields": {
        "filename": "PauseMenu\\PauseButton", "hoveredFrame": 3, "textString": "Wiki",
        "onClickMessage": f"PanelManager:OpenPanel:{pages.NS}/{page}", "textColor": "$LightButtonTextColor",
        "text/style": "$StyleFEButtonText", "focusOnMouseOver": True, "sound": "select"}}]}
    return f"{json.dumps(row)},{newline}"


def without_button(text):
    return re.sub(r'\{"type": "TableRowWidget", "name": "' + ROW + r'".*\},\r?\n', "", text)


def with_button(text, page, name):
    """The row goes first under the table: these files have trailing commas, so they are edited as text."""
    at = text.find(TABLE)
    start = text.find('"children": [', at)
    if at < 0 or start < 0:
        raise SystemExit(f"in-game wiki: {name} has no PauseTableExtra rows")
    start = text.index("\n", start) + 1
    return text[:start] + button_row(page, "\r\n" if "\r\n" in text else "\n") + text[start:]


def pause_menus(root, into, page):
    """Add the button to both pause menus, or take it out again when `page` is None."""
    for name in PAUSE:
        target = into / LAYOUTS / name
        if page is None and not target.is_file():
            continue
        source = target if target.is_file() else root / "files/data" / LAYOUTS / name
        text = without_button(source.read_bytes().decode("utf-8-sig"))
        if page is not None:
            text = with_button(text, page, name)
        bom = b"\xef\xbb\xbf" if source.read_bytes().startswith(b"\xef\xbb\xbf") else b""
        put(target, bom + text.encode("utf-8"))


def write(content, root, into, button=False):
    """{panel id: widget count}; nothing is written when a page passes the limit."""
    measure = font.load(root)
    every = pages.pages(content, measure)
    panels = {page.panel: pages.panel(measure, every, i, content["imported_text"]) for i, page in enumerate(every)}
    counts = {name: widgets(panel) for name, panel in panels.items()}
    over = {name: count for name, count in counts.items() if count > LIMIT}
    if over:
        raise SystemExit(f"in-game wiki: over {LIMIT} widgets: {over}")
    folder = into / LAYOUTS / pages.NS
    files = {f"{name.lower()}hd.json": json.dumps(panel, indent=1, ensure_ascii=False).encode("utf-8")
             for name, panel in panels.items()}
    for stale in folder.glob("*.json"):
        if stale.name not in files:
            stale.unlink()
    for name, data in files.items():
        put(folder / name, data)
    for name, data in art.frames(root, pages.FRAMES).items():
        put(into / ART / name, data)
    front = next((page for page in every if page.target == "mainpage"), every[0])
    pause_menus(root, into, front.panel if button else None)
    return counts
