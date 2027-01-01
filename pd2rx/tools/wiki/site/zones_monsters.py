"""Entries of the `zones_monsters` kind: written sections and level tables, drawn as the prose pages are."""

from . import prose

HEADING = 2  # no heading of its own before the entries
# Six to eight columns fit a phone's width only with small cells and headings that may break.
NARROW = ("<style>@media(max-width:500px){main .wn .wt{font-size:10px}main .wn .wt th,main .wn .wt td{padding:3px 2px}"
          "main .wn .wt td:not(:first-child):not(:last-child){white-space:nowrap}"
          "main .wt{font-size:11px}main .wt th,main .wt td{padding:4px 3px}}</style>")
WIDE = 6  # columns from which a table needs the small cells
order = prose.order


def key(entries):
    return prose.key(entries) + NARROW


def nested_list(block, links):
    out, depth = "", 0
    for item, level in zip(block["items"], block["levels"]):
        if level > depth:
            out += "<ul>" * (level - depth)
        else:
            out += "</li>" + "</ul></li>" * (depth - level)
        out += f"<li>{prose.inline(item, links)}"
        depth = level
    return out + "</li></ul>" * depth


def render(page, entry, picture):
    page.heading(entry["level"], entry["title"], entry=True)
    for block in entry["blocks"]:
        if block.get("levels"):
            page.add(nested_list(block, entry.get("links", {})))
            continue
        if block.get("lines"):
            page.add(prose.table(block["rows"], entry.get("links", {})).replace("\n", "<br>"))
            continue
        table = "table" if block["type"] == "grid" else block["type"]
        wide = table == "table" and len(block["rows"][0]) >= WIDE
        if wide:
            page.add('<div class="wn">')
        prose.render(page, {**entry, "level": 0, "links": entry.get("links", {}), "blocks": [{**block, "type": table}]}, picture)
        if wide:
            page.add("</div>")
