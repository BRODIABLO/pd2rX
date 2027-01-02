"""The in-game pages of the `items` kind: two columns of cards."""

from ... import marks
from .. import pages

CARD = 890


def page(font, topic, page):
    column = pages.Column(font)
    top, inner = 20, CARD - 44
    for section in page.get("imported_intro", []):
        top += column.line(10, top, 800, section["heading"], pages.GOLD, 38) + 6
        for note in section["blocks"]:
            top += column.block(10, top, pages.TEXT_WIDTH, [note["text"]], pages.look(note), 26) + 6
    ends = [top + 8 if top > 20 else top] * 2
    for entry in page["entries"]:
        side = 0 if ends[0] <= ends[1] else 1
        x, top = 10 + side * (CARD + 16), ends[side]
        column.marks.append((entry["name"], top))
        at = len(column.children)
        column.box(x, top, CARD, 1, pages.CARD)
        column.box(x, top, CARD, 3, pages.CRIMSON)
        y = top + 14
        warn = bool(entry.get("checking"))  # once, on its own line under the name
        if len(entry["blocks"]) > 1:
            y += column.line(x + 22, y, inner, entry["name"] + pages.new_mark(entry), pages.GOLD, 42)
            if warn:
                y += column.line(x + 22, y, inner, marks.LABEL, pages.RED, 26)
                warn = False
        for block in entry["blocks"]:
            new = pages.new_mark(block)
            if len(entry["blocks"]) == 1:  # a one-item card: the block title is the name
                new = new or pages.new_mark(entry)
            y += column.line(x + 22, y + 6, inner, block["title"] + new, pages.GOLD, 38) + 6
            if warn:  # a one-item card: the block title is the name
                y += column.line(x + 22, y, inner, marks.LABEL, pages.RED, 26)
                warn = False
            for lines, color in ((block["meta"], pages.LIGHT), (block["lines"], pages.BLUE),
                                 (block["bonuses"], pages.GREEN)):
                if lines:
                    y += column.block(x + 22, y, inner, lines, color)
        for note in pages.notes_of(entry):
            y += column.block(x + 22, y + 6, inner, [note["text"]], pages.look(note), 26) + 6
        height = y - top + 18
        column.children[at]["fields"]["rect"]["height"] = round(height)
        ends[side] += height + 18
    column.y = max(ends)
    return topic["title"], page["label"], page["title"], column
