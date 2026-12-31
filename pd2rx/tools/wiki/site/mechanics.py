"""Mechanics entries: one section of a page, as paragraphs, lists and tables."""

from html import escape

HEADING = 2


def key(entries):
    return ""


def order(entries):
    return entries


def table(rows):
    cells = lambda row, tag: "".join(f"<{tag}>{escape(cell)}</{tag}>" for cell in row)  # noqa: E731
    body = "".join(f"<tr>{cells(row, 'td')}</tr>" for row in rows[1:])
    return f'<div style="overflow-x:auto"><table class="wt"><tr>{cells(rows[0], "th")}</tr>{body}</table></div>'


def render(page, entry, picture):
    page.heading(entry["level"], entry["name"], entry=True)
    for block in entry["blocks"]:
        page.add(table(block["rows"]))
