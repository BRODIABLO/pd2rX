"""Entries of the `zones_monsters` kind: a heading and its table."""

from html import escape

HEADING = 3


def key(entries):
    return ""


def order(entries):
    return entries


def render(page, entry, picture):
    page.heading(HEADING, entry["name"], entry=True)
    cells = lambda tag, row: "<tr>" + "".join(f"<{tag}>{escape(x)}</{tag}>" for x in row) + "</tr>"  # noqa: E731
    page.add(f'<div style="overflow-x:auto"><table class="wt">{cells("th", entry["head"])}'
             f'{"".join(cells("td", row) for row in entry["rows"])}</table></div>')
