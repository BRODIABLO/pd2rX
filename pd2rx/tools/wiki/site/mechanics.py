"""Mechanics entries: the wiki's text and then our tables, both drawn as prose."""

from . import prose

HEADING = 2


def key(entries):
    return prose.key(entries)


def order(entries):
    return entries


def render(page, entry, picture):
    for number, block in enumerate(entry.get("imported", {}).get("blocks", []) + entry["blocks"]):
        if number == 0 and entry["level"]:
            page.heading(entry["level"], entry["name"], entry=True)
        deep = block.get("depth", 0)
        if deep:
            page.add(f'<div style="margin-left:{2 * deep}em">')
        prose.render(page, {"level": 0, "blocks": [block], "links": entry["links"]}, picture)
        if deep:
            page.add("</div>")
