"""The in-game pages of the `recipes` kind: every table as rows of wrapped columns."""

from .. import pages

LEFT, WIDTH, GAP, SIZE = 10, 1796, 24, 26


def widths(count):
    """The first column of a two-column recipe table is its ingredients; of a chance table, the result."""
    if count == 2:
        first = 1000
    else:
        first = 520 if count > 3 else 700
    return [first, *[(WIDTH - first - GAP * (count - 1)) // (count - 1)] * (count - 1)]


def row(column, cells, color):
    x, heights = LEFT, []
    for value, width in zip(cells, widths(len(cells))):
        heights.append(column.block(x, column.y, width, [value] if isinstance(value, str) else value, color, SIZE))
        x += width + GAP
    column.y += max(heights) + 10


def page(font, topic, page):
    column = pages.Column(font)
    for entry in page["entries"]:
        column.marks.append((entry["name"], column.y))
        column.y += column.line(LEFT, column.y, WIDTH, entry["name"], pages.GOLD, 38) + 8
        for table in entry["tables"]:
            if table["title"]:
                column.y += column.line(LEFT, column.y, WIDTH, table["title"], pages.ORANGE, 30) + 4
            row(column, table["head"], pages.GOLD)
            for cells in table["rows"]:
                row(column, cells, pages.WHITE)
            column.y += 16
        for note in pages.notes_of(entry):
            column.y += column.block(LEFT, column.y, WIDTH, [note["text"]], pages.look(note), SIZE) + 6
        column.y += 20
    return "Recipes", page["label"], page["title"], column
