"""The in-game pages of the `items` kind: two columns of cards."""

from .. import pages

CARD = 890


def page(font, topic, page):
    column = pages.Column(font)
    ends, inner = [20, 20], CARD - 44
    for entry in page["entries"]:
        side = 0 if ends[0] <= ends[1] else 1
        x, top = 10 + side * (CARD + 16), ends[side]
        column.marks.append((entry["name"], top))
        at = len(column.children)
        column.box(x, top, CARD, 1, pages.CARD)
        column.box(x, top, CARD, 3, pages.CRIMSON)
        y = top + 14
        if len(entry["blocks"]) > 1:
            y += column.line(x + 22, y, inner, entry["name"], pages.GOLD, 42)
        for block in entry["blocks"]:
            y += column.line(x + 22, y + 6, inner, block["title"], pages.GOLD, 38) + 6
            for lines, color in ((block["meta"], pages.LIGHT), (block["lines"], pages.BLUE),
                                 (block["bonuses"], pages.GREEN)):
                if lines:
                    y += column.block(x + 22, y, inner, lines, color)
        height = y - top + 18
        column.children[at]["fields"]["rect"]["height"] = round(height)
        ends[side] += height + 18
    column.y = max(ends)
    return topic["title"], page["label"], page["title"], column
