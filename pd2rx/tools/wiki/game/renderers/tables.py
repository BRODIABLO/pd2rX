"""The in-game pages of the `tables` kind: one text block per column, its rows padded to the same line count."""

from itertools import groupby

from .. import pages

SIZE, INDENT = 26, 30
RULED = 300  # rows a page can hold with a rule under each and stay under the game's 1,000 widgets


def widths(head):
    total = sum(weight for _, weight in head)
    return [int(pages.TEXT_WIDTH * weight / total) for _, weight in head]


def table(column, rows, ruled):
    first = rows[0]
    columns = widths(first["head"])
    column.marks.append((first["group"], column.y))
    column.line(10, column.y, pages.TEXT_WIDTH, first["group"], pages.GOLD, 34)
    column.y += 56
    for note in first["notes"]:
        column.y += column.block(10, column.y, pages.TEXT_WIDTH, [note], pages.LIGHT, SIZE) + 6
    # a title too wide for its column goes on to a second line, and the header box grows with it
    titles = [column.font.wrap(pages.plain(title), width - pages.MIN_GAP, SIZE)
              for (title, _), width in zip(first["head"], columns)]
    lines = max(map(len, titles))
    height = lines * SIZE * pages.PITCH
    column.box(10, column.y, pages.TEXT_WIDTH, height + 5, pages.HEAD)
    x = 10
    for title, width in zip(titles, columns):
        if lines == 1:
            column.line(x + 8, column.y + 2, width - pages.MIN_GAP, title[0], pages.GOLD, SIZE)
        else:
            column.text(x + 8, column.y + 2, width - pages.MIN_GAP, height, "\n".join(title), pages.GOLD, SIZE,
                        top=True)
        x += width
    column.y += height + 11
    wrapped = [[column.font.wrap(pages.plain(cell), width - pages.MIN_GAP, SIZE)
                for cell, width in zip([entry["row"][0] + pages.new_mark(entry), *entry["row"][1:]], columns)]
               for entry in rows]
    heights = [max(map(len, cells)) for cells in wrapped]
    x = 10
    for i, width in enumerate(columns):
        text = [line for cells, height in zip(wrapped, heights) for line in cells[i] + [""] * (height - len(cells[i]))]
        column.text(x + 8, column.y, width - pages.MIN_GAP, sum(heights) * SIZE * pages.PITCH, "\n".join(text),
                    pages.WHITE, SIZE, top=True)
        x += width
    for height in heights:
        column.y += height * SIZE * pages.PITCH
        if ruled:
            column.box(10, column.y - 1, pages.TEXT_WIDTH, 3, pages.CRIMSON)
    column.y += 30


def explanations(column, sections):
    """The wiki's sections before the tables: one text block per run of statements with the same look and depth.

    A statement nobody has checked is left out."""
    for section in sections:
        column.marks.append((section["heading"], column.y))
        column.y += column.line(10, column.y, pages.TEXT_WIDTH, section["heading"], pages.GOLD, 38) + 8
        shown = [block for block in section["blocks"] if block["checked"] or block["corrected"]]
        for (color, depth), run in groupby(shown, key=lambda block: (pages.look(block), block["depth"])):
            x = 10 + INDENT * depth
            texts = [f"- {block['text']}" if depth else block["text"] for block in run]
            column.y += column.block(x, column.y, pages.TEXT_WIDTH + 10 - x, texts, color, SIZE) + 6
        column.y += 18


def page(font, topic, page):
    column, rows = pages.Column(font), []
    explanations(column, page.get("imported_intro", []))
    for entry in page["entries"]:
        rows.append(entry)
        if entry.get("last"):
            table(column, rows, len(page["entries"]) <= RULED)
            rows = []
    return "Items", page["label"], page["title"], column
