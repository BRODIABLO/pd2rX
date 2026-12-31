"""The in-game pages of the `mechanics` kind: one text widget per table column, so a table costs few widgets."""

from .. import pages

SIZE, CELL_SIZE = 30, 28


def table(column, rows):
    """Columns share the width by their longest cell; every cell is one line."""
    wanted = [max(column.font.width(pages.plain(row[i]), CELL_SIZE) for row in rows) + 2 * pages.MIN_GAP
              for i in range(len(rows[0]))]
    scale = min(1, pages.TEXT_WIDTH / sum(wanted))
    size, x = int(CELL_SIZE * scale), 10
    height = round(size * pages.PITCH * len(rows))
    column.box(10, column.y, round(sum(wanted) * scale), round(size * pages.PITCH), pages.HEAD)
    for i, width in enumerate(wanted):
        text = "\n".join(pages.plain(row[i]) for row in rows)
        column.text(x + pages.MIN_GAP, column.y, width * scale - pages.MIN_GAP, height, text, pages.WHITE, size,
                    top=True)
        x += width * scale
    column.y += height + 14


def page(font, topic, page):
    column = pages.Column(font)
    for entry in page["entries"]:
        column.y += 16
        column.marks.append((entry["name"], column.y))
        column.box(10, column.y, pages.TEXT_WIDTH, 3, pages.CRIMSON)
        column.y += 12
        column.y += column.line(10, column.y, pages.TEXT_WIDTH, entry["name"], pages.GOLD, 40) + 10
        for block in entry["blocks"]:
            table(column, block["rows"])
    return topic["title"], page["label"], page["title"], column
