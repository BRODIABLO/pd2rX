"""Mechanics entries: the wiki's text and then our tables, both drawn as prose."""

from . import prose

HEADING = 2


def key(entries):
    return prose.key(entries)


def order(entries):
    return entries


def render(page, entry, picture):
    if entry["level"]:  # also a chapter whose text is all in its subsections
        page.heading(entry["level"], entry["name"], entry=True)
    for block in entry.get("imported", {}).get("blocks", []) + entry["blocks"]:
        deep = block.get("depth", 0)
        if deep:
            page.add(f'<div style="margin-left:{2 * deep}em">')
        prose.render(page, {"level": 0, "blocks": [block], "links": entry["links"]}, picture)
        if deep:
            page.add("</div>")
