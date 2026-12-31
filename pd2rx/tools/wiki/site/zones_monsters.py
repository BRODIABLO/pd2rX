"""Entries of the `zones_monsters` kind: written sections and level tables, drawn as the prose pages are."""

from . import prose

HEADING = 2  # no heading of its own before the entries
# Six to eight columns fit a phone's width only with small cells and headings that may break.
NARROW = ("<style>@media(max-width:500px){main .wt{font-size:10px}main .wt th,main .wt td{padding:3px 2px}"
          "main .wt td:not(:first-child):not(:last-child){white-space:nowrap}}</style>")
order = prose.order


def key(entries):
    return prose.key(entries) + NARROW


def render(page, entry, picture):
    blocks = [{**block, "type": "table"} if block["type"] == "grid" else block for block in entry["blocks"]]
    page.heading(entry["level"], entry["title"], entry=True)
    prose.render(page, {**entry, "level": 0, "links": {}, "blocks": blocks}, picture)
