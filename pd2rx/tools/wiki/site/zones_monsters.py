"""Entries of the `zones_monsters` kind: written sections and level tables, drawn as the prose pages are."""

from . import prose

HEADING = 2  # no heading of its own before the entries
key, order = prose.key, prose.order


def render(page, entry, picture):
    blocks = [{**block, "type": "table"} if block["type"] == "grid" else block for block in entry["blocks"]]
    page.heading(entry["level"], entry["title"], entry=True)
    prose.render(page, {**entry, "level": 0, "links": {}, "blocks": blocks}, picture)
