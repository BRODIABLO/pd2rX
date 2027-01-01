"""The in-game pages of the `prose` kind: text in one column, link lists as buttons, tables as columns."""

import math
import re

from .. import pages
from ...site.prose import MARKUP

SIZE, CELL_SIZE, WIDE = 30, 28, pages.TEXT_WIDTH
LINK_HEIGHT, LINK_FLOOR = 56, 22  # a list of links: its row, and the smallest size its labels may take
LINKS_ONLY = re.compile(r"\[\[[^\]]*\]\](?: - \[\[[^\]]*\]\])*")


def words(text):
    """The text without markup: a link is its label, an outside link also shows its address."""
    out = []
    for part in MARKUP.split(text):
        if part.startswith("[["):
            out.append(part[2:-2].split("|")[-1])
        elif part.startswith("[http"):
            address, _, label = part[1:-1].partition(" ")
            out.append(f"{label} ({address})" if label else address)
        elif part == "{pd2rX}":
            out.append(" [pd2rX]")
        else:
            out.append(part[2:-2] if part.startswith("**") and len(part) > 4 else part)
    return "".join(out)


def link_grid(column, text, links):
    """A paragraph of links only: a button to each page there is, grey text for the others. Four per row, or three
    when a label needs the room; one size for the whole list."""
    parts = [part.partition("|") for part in re.findall(r"\[\[([^\]]*)\]\]", text)]
    labels = [pages.plain(label or target) for target, _, label in parts]
    per_row = 4 if all(column.font.width(label, SIZE) <= WIDE // 4 - 40 for label in labels) else 3
    pitch = WIDE // per_row
    width = pitch - 20
    size = max(LINK_FLOOR, min(column.font.fit(label, width - 20, SIZE) for label in labels))
    for i, ((target, _, _), label) in enumerate(zip(parts, labels)):
        x, y = 10 + i % per_row * pitch, column.y + i // per_row * LINK_HEIGHT
        found = links.get(target.strip())
        if found:
            column.children.append(pages.button(column.name("B"), x, y, label, "$LightButtonTextColor", size,
                                                pages.slug(found[1]), width, LINK_HEIGHT - 8))
        else:
            column.text(x, y, width, LINK_HEIGHT - 8, label, pages.GREY, size, "center")
    column.y += -(-len(parts) // per_row) * LINK_HEIGHT


def widths(font, rows):
    """Each column as wide as its longest cell; the columns wider than an equal share split what the others leave."""
    wanted = [1 + math.ceil(max(font.width(pages.plain(words(row[i])), CELL_SIZE) for row in rows)) + 2 * pages.MIN_GAP
              for i in range(len(rows[0]))]
    out, left, open_columns = [0] * len(wanted), WIDE, sorted(range(len(wanted)), key=lambda i: wanted[i])
    while open_columns:
        i = open_columns.pop(0)
        out[i] = min(wanted[i], left / (len(open_columns) + 1))
        left -= out[i]
    return out


def table(column, rows):
    spans = widths(column.font, rows)
    for number, row in enumerate(rows):
        at, x, height = len(column.children), 10, 0
        if number % 2 == 0:
            column.box(10, column.y, sum(spans), 1, pages.STRIPE if number else pages.HEAD)
        for cell, span in zip(row, spans):
            height = max(height, column.block(x + pages.MIN_GAP, column.y + 4, span - 2 * pages.MIN_GAP, [words(cell)],
                                              pages.WHITE if number else pages.GOLD, CELL_SIZE))
            x += span
        if number % 2 == 0:
            column.children[at]["fields"]["rect"]["height"] = round(height + 8)
        column.y += height + 8


def draw(column, block, links):
    kind = block["type"]
    if kind == "h3":
        column.y += column.line(10, column.y, WIDE, block["text"], pages.GOLD, 34)
    elif kind == "table":
        table(column, block["rows"])
    elif kind == "p" and LINKS_ONLY.fullmatch(block["text"]):
        link_grid(column, block["text"], links)
    elif kind == "p":
        column.y += column.block(10, column.y, WIDE, [words(block["text"])], pages.WHITE, SIZE)
    else:
        for number, item in enumerate(block["items"], 1):
            mark = "-" if kind == "ul" else f"{number}."
            column.y += column.block(40, column.y, WIDE - 30, [f"{mark} {words(item)}"], pages.WHITE, SIZE) + 4
    column.y += 14


def page(font, topic, page):
    column = pages.Column(font)
    for entry in page["entries"]:
        if entry["level"]:
            column.y += 16
            column.marks.append((entry["name"], column.y))
            column.box(10, column.y, WIDE, 3, pages.CRIMSON)
            column.y += 12
            column.y += column.line(10, column.y, WIDE, entry["name"], pages.GOLD, 40) + 10
        for block in entry["blocks"]:
            draw(column, block, entry["links"])
    if not column.marks:  # a page without sections still has its Contents
        column.marks.append((page["title"], 20))
    return topic["title"], page["label"], page["title"], column
