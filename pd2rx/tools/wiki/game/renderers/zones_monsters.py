"""In-game pages of the `zones_monsters` kind: one text box per table column, so a long table costs few widgets."""

from .. import pages

SIZE = 28
NAME_SHARE = 0.34  # of the page's width, for the first column


def table(font, column, head, rows):
    cells = [[pages.plain(x) for x in line] for line in (head, *rows)]
    first = pages.TEXT_WIDTH * NAME_SHARE
    widths = [first] + [(pages.TEXT_WIDTH - first - 20) / (len(head) - 1)] * (len(head) - 1)
    size = min(font.fit(text, widths[i] - pages.MIN_GAP, SIZE) for line in cells for i, text in enumerate(line) if text)
    height = size * pages.PITCH * len(cells)
    column.box(10, column.y, pages.TEXT_WIDTH, size * pages.PITCH, pages.HEAD)
    x = 20
    for i, width in enumerate(widths):
        column.text(x, column.y, width - pages.MIN_GAP, height, "\n".join(line[i] for line in cells), pages.WHITE, size,
                    top=True)
        x += width
    column.y += height + 24


def page(font, topic, page):
    column = pages.Column(font)
    for entry in page["entries"]:
        column.marks.append((entry["name"], column.y))
        column.line(10, column.y, 800, entry["name"], pages.GOLD, 38)
        column.y += 70
        table(font, column, entry["head"], entry["rows"])
    return "Topics", page["label"], page["title"], column
