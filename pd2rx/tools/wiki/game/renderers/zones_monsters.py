"""In-game pages of the `zones_monsters` kind: the prose pages' text, and one text box per level table column."""

from .. import pages
from . import prose

SIZE = 28
NAME_SHARE = 0.34  # of the page's width, for the first column
ROWS = 40  # lines of one text box; a longer table goes on under a repeated head


def grid(column, rows, share=NAME_SHARE):
    """A long table as one text box per column, so it costs few widgets."""
    cells = [[pages.plain(x) for x in line] for line in rows]
    first = pages.TEXT_WIDTH * share
    count = len(cells[0]) - 1
    widths = [first] + [(pages.TEXT_WIDTH - first - 20) / count] * count
    size = min(column.font.fit(text, widths[i] - pages.MIN_GAP, SIZE)
               for line in cells for i, text in enumerate(line) if text)
    head, body = cells[0], cells[1:]
    for start in range(0, len(body), ROWS - 1):
        part = [head, *body[start:start + ROWS - 1]]
        height = size * pages.PITCH * len(part)
        column.box(10, column.y, pages.TEXT_WIDTH, size * pages.PITCH, pages.HEAD)
        x = 20
        for i, width in enumerate(widths):
            column.text(x, column.y, width - pages.MIN_GAP, height, "\n".join(line[i] for line in part), pages.WHITE,
                        size, top=True)
            x += width
        column.y += height + 24


def page(font, topic, page):
    column = pages.Column(font)
    for entry in page["entries"]:
        column.y += 16
        column.marks.append((entry["title"], column.y))
        if entry["level"] == 2:
            column.box(10, column.y, pages.TEXT_WIDTH, 3, pages.CRIMSON)
            column.y += 12
        column.y += column.line(10, column.y, pages.TEXT_WIDTH, entry["title"], pages.GOLD,
                                40 if entry["level"] == 2 else 34) + 10
        for block in entry["blocks"]:
            if block["type"] == "grid":
                grid(column, block["rows"], block.get("share", NAME_SHARE))
            else:
                prose.draw(column, block, entry.get("links", {}))
    return topic["title"], page["label"], page["title"], column
