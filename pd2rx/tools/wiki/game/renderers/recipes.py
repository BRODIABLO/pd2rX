"""The in-game pages of the `recipes` kind: every table as rows of wrapped columns."""

from itertools import groupby

from .. import pages

LEFT, WIDTH, GAP, SIZE = 10, 1796, 24, 26
CHUNK = 12  # rows in one text block


def widths(count):
    """The first column of a two-column recipe table is its ingredients; of a chance table, the result."""
    if count == 2:
        first = 1000
    else:
        first = 520 if count > 3 else 700
    return [first, *[(WIDTH - first - GAP * (count - 1)) // (count - 1)] * (count - 1)]


def rows(column, found, color):
    """One text block per column, so that a long table stays under the widget limit, and a rule under each row.
    A cell with fewer lines than its neighbours is padded, which keeps the rows level."""
    cells = [[[line for text in ([value] if isinstance(value, str) else value)
               for line in column.font.wrap(pages.plain(text), width, SIZE)]
              for value, width in zip(row, widths(len(row)))] for row in found]
    heights = [max(map(len, row)) for row in cells]
    top, x = column.y, LEFT
    for i, width in enumerate(widths(len(found[0]))):
        column.block(x, top, width, [line for row, height in zip(cells, heights)
                                     for line in row[i] + [""] * (height - len(row[i]))], color, SIZE)
        x += width + GAP
    for height in heights:
        column.y += height * SIZE * pages.PITCH
        column.box(LEFT, column.y - 1, WIDTH, 3, pages.CRIMSON)
    column.y += 8


def page(font, topic, page):
    column = pages.Column(font)
    pages.explanations(column, page.get("imported_intro", []))
    for entry in page["entries"]:
        column.marks.append((entry["name"], column.y))
        name = entry["name"] + pages.new_mark(entry)
        column.y += column.line(LEFT, column.y, WIDTH, name, pages.GOLD, 38) + 8
        for table in entry["tables"]:
            head, new = table["head"], pages.new_mark(table)
            if table["title"]:
                column.y += column.line(LEFT, column.y, WIDTH, table["title"] + new, pages.ORANGE, 30) + 4
            elif new:  # no title to say it after
                head = [head[0] + new, *head[1:]]
            rows(column, [head], pages.GOLD)
            fixed = table.get("fixed", {})
            for start in range(0, len(table["rows"]), CHUNK):
                chunk = enumerate(table["rows"][start:start + CHUNK], start)
                for corrected, run in groupby(chunk, lambda numbered: str(numbered[0]) in fixed):
                    rows(column, [row for _, row in run], pages.GREEN if corrected else pages.WHITE)
            column.y += 16
        for row in entry.get("fix_rows", []):
            column.y += column.block(LEFT, column.y, WIDTH, [" - ".join(row["cells"])], pages.GREEN, SIZE) + 6
        for note in pages.notes_of(entry):
            column.y += column.block(LEFT, column.y, WIDTH, [note["text"]], pages.look(note), SIZE) + 6
        column.y += 20
    return "Recipes", page["label"], page["title"], column
