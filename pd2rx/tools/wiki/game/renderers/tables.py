"""The in-game pages of the `tables` kind: one text block per column, its rows padded to the same line count."""

from .. import pages

SIZE = 26


def table(column, rows):
    first = rows[0]
    total = sum(weight for _, weight in first["head"])
    widths = [int(pages.TEXT_WIDTH * weight / total) for _, weight in first["head"]]
    column.marks.append((first["group"], column.y))
    column.line(10, column.y, pages.TEXT_WIDTH, first["group"], pages.GOLD, 34)
    column.y += 56
    for note in first["notes"]:
        column.y += column.block(10, column.y, pages.TEXT_WIDTH, [note], pages.LIGHT, SIZE) + 6
    column.box(10, column.y, pages.TEXT_WIDTH, 44, pages.HEAD)
    x = 10
    for (title, _), width in zip(first["head"], widths):
        column.line(x + 8, column.y + 2, width - pages.MIN_GAP, title, pages.GOLD, SIZE)
        x += width
    column.y += 50
    wrapped = [[column.font.wrap(pages.plain(cell), width - pages.MIN_GAP, SIZE)
                for cell, width in zip(entry["row"], widths)] for entry in rows]
    heights = [max(map(len, cells)) for cells in wrapped]
    x = 10
    for i, width in enumerate(widths):
        text = [line for cells, height in zip(wrapped, heights) for line in cells[i] + [""] * (height - len(cells[i]))]
        column.text(x + 8, column.y, width - pages.MIN_GAP, sum(heights) * SIZE * pages.PITCH, "\n".join(text),
                    pages.WHITE, SIZE, top=True)
        x += width
    column.y += sum(heights) * SIZE * pages.PITCH + 30


def page(font, topic, page):
    column, rows = pages.Column(font), []
    for entry in page["entries"]:
        rows.append(entry)
        if entry.get("last"):
            table(column, rows)
            rows = []
    return "Items", page["label"], page["title"], column
