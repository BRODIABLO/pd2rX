"""Mechanics entries: the wiki's text and then our tables, both drawn as prose."""

from . import prose

HEADING = 2
# on a narrow screen the column of values of a frame table would be a few letters wide: the table scrolls instead
FRAMES = "<style>.rxf td:last-child{min-width:16em}</style>"


def key(entries):
    return prose.key(entries) + FRAMES


def order(entries):
    return entries


def render(page, entry, picture):
    if entry["level"]:  # also a chapter whose text is all in its subsections
        page.heading(entry["level"], entry.get("heading", entry["name"]), entry=True)
    for block in entry.get("imported", {}).get("blocks", []) + entry["blocks"]:
        deep = block.get("depth", 0)
        frames = block["type"] == "table" and block["rows"][0][-1].endswith("needed (frames)")
        if deep or frames:
            page.add(f'<div style="margin-left:{2 * deep}em"{" class=rxf" if frames else ""}>')
        prose.render(page, {"level": 0, "blocks": [block], "links": entry["links"]}, picture)
        if deep or frames:
            page.add("</div>")
