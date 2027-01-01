"""The in-game pages of the `mechanics` kind: the wiki's text and then our tables, both drawn as prose.

A nested list draws like its parent: the prose list has one level. The tables of the Breakpoints page are hundreds of
rows long: a text box per cell would pass the widgets a page may hold, so each of their columns is one text box for
every thirty rows, under its heading row again.
"""

from . import prose
from .. import pages

CHUNK = 30  # rows under one heading row, and in one text box
BAND = 5  # rows between two blank lines, which lead the eye from one column to the next


def columns(column, rows):
    """A table as one text box per column and CHUNK rows. The heading row is its own row of boxes."""
    spans = prose.widths(column.font, rows)
    inner = [span - 2 * pages.MIN_GAP for span in spans]
    wrapped = [[column.font.wrap(pages.plain(prose.words(cell)) or "-", width, prose.CELL_SIZE)
                for cell, width in zip(row, inner)] for row in rows]
    left = [10 + sum(spans[:at]) + pages.MIN_GAP for at in range(len(spans))]
    head = wrapped[0]
    height = max(map(len, head)) * prose.CELL_SIZE * pages.PITCH
    for start in range(1, len(wrapped), CHUNK):
        column.box(10, column.y, sum(spans), height + 8, pages.HEAD)
        for x, width, lines in zip(left, inner, head):
            column.text(x, column.y + 4, width, height, "\n".join(lines), pages.GOLD, prose.CELL_SIZE, top=True)
        column.y += height + 8
        boxes(column, left, inner, wrapped[start:start + CHUNK])


def boxes(column, left, inner, body):
    texts = [[] for _ in left]
    for number, row in enumerate(body):
        tall = max(map(len, row))
        gap = [" "] if number and number % BAND == 0 else []
        for text, lines in zip(texts, row):
            text += gap + lines + [" "] * (tall - len(lines))  # a space: an empty line may be dropped
    height = len(texts[0]) * prose.CELL_SIZE * pages.PITCH
    for x, width, lines in zip(left, inner, texts):
        column.text(x, column.y + 4, width, height, "\n".join(lines), pages.WHITE, prose.CELL_SIZE, top=True)
    column.y += height + 22


def long_page(font, topic, page):
    column = pages.Column(font)
    for entry in page["entries"]:
        if entry["level"]:
            column.y += 16
            column.marks.append((entry["name"], column.y))
            column.box(10, column.y, prose.WIDE, 3, pages.CRIMSON)
            column.y += 12
            column.y += column.line(10, column.y, prose.WIDE, entry["name"], pages.GOLD, 40) + 10
        for block in entry["blocks"]:
            if block["type"] == "table":
                columns(column, block["rows"])
            else:
                prose.draw(column, block, entry["links"])
    return topic["title"], page["label"], page["title"], column


def page(font, topic, page):
    entries = [{**entry, "blocks": entry.get("imported", {}).get("blocks", []) + entry["blocks"]}
               for entry in page["entries"]]
    drawn = long_page if page["id"] == "Breakpoints" else prose.page
    return drawn(font, topic, {**page, "entries": entries})
