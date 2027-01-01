"""The in-game pages of the `mechanics` kind: the wiki's text and then our tables, both drawn as prose.

A nested list stands further in than the line it belongs to. The tables of the Breakpoints page are hundreds of
rows long: a text box per cell would pass the widgets a page may hold, so each of their columns is one text box for
every thirty rows, under its heading row again.
"""

import math

from . import prose
from .. import pages

CHUNK = 30  # rows under one heading row, and in one text box
BAND = 5  # rows between two blank lines, which lead the eye from one column to the next
LABEL = 300  # a label column of a frame table wraps above this width, which leaves the room to the frames
INDENT = 40  # of a list, and of each level under it
# Contents has room for about 15 letters; a longer heading is listed there by a shorter name.
SHORT = {
    "Individual Items": "Items",
    "General Balancing": "Balancing",
    "Non-Player Characters": "NPCs",
    "Numbers (Rounding)": "Rounding",
    "Melee splash and ranged weapons": "Ranged Splash",
    "Local and Global Affixes": "Affix Scope",
    "Critical Damage": "Crits",
    "Life and Mana Steal": "Leech",
    "Leech Reductions": "Reductions",
    "Player Count Scaling": "Player Count",
    "Crushing Blow Efficiency": "CB Efficiency",
    "Curse Duration / Resistance": "Curses",
    "Reducing Resistances": "Lower Resists",
    "Breaking Immunes": "Immunes",
    "Effectiveness vs Immunes": "vs Immunes",
    "Effectiveness vs Negative Resistance": "vs Negative",
    "Poison Length Reduced": "Poison Length",
    "Item drop mechanics": "Item Drops",
    "Item drop Basics": "Drop Basics",
    "What's different from LoD?": "Drop Changes",
    "Drop rates compared with LoD": "LoD Compared",
    "Faster Cast Rate": "Cast Rate",
    "Faster Hit Recovery": "Hit Recovery",
    "Faster Block Rate": "Block Rate",
    "Multi-Hit Skills": "Multi-Hit",
    "OSkill Wereform": "OSkill Forms",
    "Attack Speed Thresholds": "IAS Values",
    "Faster Run/Walk Thresholds": "Run/Walk",
    "Magic Find Thresholds": "Magic Find",
}


def widths(font, rows):
    """The columns of a table. In a table of frames the last column holds long lists: every other column is only as
    wide as its cells and the words of its heading, and the last one takes the rest."""
    if not rows[0][-1].endswith("needed (frames)"):
        return prose.widths(font, rows)
    spans = []
    for at in range(len(rows[0]) - 1):
        cells = [pages.plain(prose.words(row[at])) for row in rows]
        words = [word for cell in cells for word in cell.split()]
        need = max(min(max(font.width(cell, prose.CELL_SIZE) for cell in cells[1:]), LABEL),
                   max(font.width(word, prose.CELL_SIZE) for word in words))
        spans.append(1 + math.ceil(need) + 2 * pages.MIN_GAP)
    return [*spans, prose.WIDE - sum(spans)]


def columns(column, rows):
    """A table as one text box per column and CHUNK rows. The heading row is its own row of boxes."""
    spans = widths(column.font, rows)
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


def nested(column, block):
    for number, item in enumerate(block["items"], 1):
        mark = "-" if block["type"] == "ul" else f"{number}."
        x = INDENT * (block["depth"] + 1)
        column.y += column.block(x, column.y, prose.WIDE + 10 - x, [f"{mark} {prose.words(item)}"], pages.WHITE,
                                 prose.SIZE) + 4
    column.y += 14


def draw(font, topic, page, table):
    column = pages.Column(font)
    for entry in page["entries"]:
        if entry["level"]:
            name = entry.get("heading", entry["name"])
            column.y += 16
            column.marks.append((SHORT.get(name, name), column.y))
            column.box(10, column.y, prose.WIDE, 3, pages.CRIMSON)
            column.y += 12
            column.y += column.line(10, column.y, prose.WIDE, name, pages.GOLD, 40) + 10
        for block in entry["blocks"]:
            if block["type"] == "table":
                table(column, block["rows"])
            elif block.get("depth"):
                nested(column, block)
            else:
                prose.draw(column, block, entry["links"])
    if not column.marks:  # a page without sections still has its Contents
        column.marks.append((page["title"], 20))
    return topic["title"], page["label"], page["title"], column


def page(font, topic, page):
    entries = [{**entry, "blocks": entry.get("imported", {}).get("blocks", []) + entry["blocks"]}
               for entry in page["entries"]]
    # the pages of Breakpoints, by the wiki page they come from
    table = columns if page["wiki_page"] == "Breakpoints" else prose.table
    return draw(font, topic, {**page, "entries": entries}, table)
