"""In-game pages of the `zones_monsters` kind: the prose pages' text, and one text box per level table column."""

from ... import pd2r
from .. import pages
from . import prose

SIZE = 28
ROOM = pages.TEXT_WIDTH - 20  # a grid whose columns need more is drawn smaller; the width test refuses it
# Contents has room for about 15 letters; a longer heading is listed there by a shorter name.
SHORT = {
    "Level 85 Zone Info": "Level 85",
    "Map Modification": "Modifications",
    "List of Map Affixes": "Affix List",
    "Magic and rare maps": "Magic and Rare",
    "Magic maps only": "Magic Only",
    "Resistances of Monsters Added by Affixes": "Affix Monsters",
    "Fall of Caldeum": "Caldeum",
    "Ruins of Viz-Jun": "Viz-Jun",
    "Shadows of Westmarch": "Westmarch",
    "Tomb of Zoltun Kulle": "Zoltun Kulle",
    "Canyon of Sescheron": "Sescheron",
    "Descent From Mount Arreat": "Mount Arreat",
    "Fortress of Aranoch": "Aranoch",
    "Halls of Torture": "Torture",
    "Horazon's Memory": "Horazon",
    "Pandemonium Citadel": "Citadel",
    "Sewers of Harrogath": "Harrogath",
    "Throne of Insanity": "Insanity",
    "Kehjistan Marketplace": "Kehjistan",
    "Arreat Battlefield": "Battlefield",
    "Skovos Stronghold": "Skovos",
    "Tier 4 (Dungeons)": "Tier 4",
    "Plains of Torment": "Torment",
    "Sanctuary of Sin": "Sanctuary",
    "Steppes of Daken-Shar": "Daken-Shar",
    "Warlord of Blood": "Blood Warlord",
    "Source of Information on this Page": "Sources",
    "Regular Monsters": "Regulars",
    "Special Monsters": "Specials",
    "Uber Tristram Prime Evils": "Uber Tristram",
    "Rathma and Mendeln": "Rathma",
    "Skill Information": "Skills",
    "Act 1 Rogue Scout": "Rogue Scout",
    "Act 2 Desert Guard": "Desert Guard",
    "Act 3 Iron Wolf": "Iron Wolf",
    "Act 4 Ascendant": "Ascendant",
    "Act 5 Barbarian": "Barbarian",
}
SUBSECTIONS = ("Maps",)  # the pages whose Contents also lists the smaller headings
ROWS = 40  # lines of one text box; a longer table goes on under a repeated head


def starred(rows):
    """(rows, note): a narrow cell has no room for a mark's words, so it gets "*" and one note says them."""
    head, notes = rows[0], []
    first = [pd2r.plain(row[0]) for row in rows[1:]]
    out = [head]
    for row, name in zip(rows[1:], first):
        said, cells = [], []
        for column, cell in enumerate(row):
            token = pd2r.TOKEN.search(cell)
            if token:
                cell = (pd2r.plain(cell) or "-") + "*"
                said.append("new in pd2rX" if token[1] is None else f"{head[column]} in PD2R: {token[1] or 'none'}")
            cells.append(cell)
        if said:
            if first.count(name) > 1:  # the second column tells rows of one name apart
                name = f"{name} {pd2r.plain(row[1])}"
            notes.append(f"{name}: {', '.join(said)}")
        out.append(cells)
    return out, "* " + "; ".join(notes) if notes else ""


def grid(column, rows):
    """A long table as one text box per column, so it costs few widgets. Each column is as wide as its longest
    cell, and they share what is left of the page."""
    rows, note = starred(rows)
    cells = [[pages.plain(x) or "-" for x in line] for line in rows]
    needed = [max(column.font.width(line[i], SIZE) for line in cells) + pages.MIN_GAP + 2 for i in range(len(cells[0]))]
    widths = [width * ROOM / sum(needed) for width in needed]
    size = min(column.font.fit(text, widths[i] - pages.MIN_GAP, SIZE)
               for line in cells for i, text in enumerate(line))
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
    if note:
        column.y += column.block(10, column.y, pages.TEXT_WIDTH, [note], pages.LIGHT, SIZE) + 24


def name_widths(font, rows):
    """The prose table's columns, with the first wide enough for every name; the last, which may wrap, gives way."""
    spans = prose.widths(font, rows)
    needed = max(font.width(pages.plain(prose.words(row[0])), prose.CELL_SIZE) for row in rows) + 2 * pages.MIN_GAP + 2
    extra = max(0, needed - spans[0])
    return [spans[0] + extra, *spans[1:-1], spans[-1] - extra]


def name_table(column, rows):
    """A prose table whose names stay on one line: a name that wraps can leave a lone digit."""
    spans = name_widths(column.font, rows)
    for number, row in enumerate(rows):
        at, x, height = len(column.children), 10, 0
        if number % 2 == 0:
            column.box(10, column.y, sum(spans), 1, pages.STRIPE if number else pages.HEAD)
        for cell, span in zip(row, spans):
            height = max(height, column.block(x + pages.MIN_GAP, column.y + 4, span - 2 * pages.MIN_GAP,
                                              [prose.words(cell)], pages.WHITE if number else pages.GOLD,
                                              prose.CELL_SIZE))
            x += span
        if number % 2 == 0:
            column.children[at]["fields"]["rect"]["height"] = round(height + 8)
        column.y += height + 8
    column.y += 14


def line_table(column, rows):
    """A prose table whose cells keep their own lines; each column is as wide as its longest line needs."""
    longest = [[max(cell.split("\n"), key=lambda line: column.font.width(pages.plain(line), prose.CELL_SIZE))
                for cell in row] for row in rows]
    spans = prose.widths(column.font, longest)
    for number, row in enumerate(rows):
        at, x, height = len(column.children), 10, 0
        if number % 2 == 0:
            column.box(10, column.y, sum(spans), 1, pages.STRIPE if number else pages.HEAD)
        for cell, span in zip(row, spans):
            height = max(height, column.block(x + pages.MIN_GAP, column.y + 4, span - 2 * pages.MIN_GAP,
                                              [prose.words(line) for line in cell.split("\n")],
                                              pages.WHITE if number else pages.GOLD, prose.CELL_SIZE))
            x += span
        if number % 2 == 0:
            column.children[at]["fields"]["rect"]["height"] = round(height + 8)
        column.y += height + 8
    column.y += 14


def nested_list(column, block):
    """A list whose sub-items stand further in than the line they belong to."""
    for item, level in zip(block["items"], block["levels"]):
        x = 40 * level
        column.y += column.block(x, column.y, pages.TEXT_WIDTH + 10 - x, [f"- {prose.words(item)}"], pages.WHITE,
                                 prose.SIZE) + 4
    column.y += 14


def page(font, topic, page):
    column = pages.Column(font)
    for entry in page["entries"]:
        column.y += 16
        column.marks.append((SHORT.get(entry["title"], entry["title"]), column.y))
        if entry["level"] == 2:
            column.box(10, column.y, pages.TEXT_WIDTH, 3, pages.CRIMSON)
            column.y += 12
        column.y += column.line(10, column.y, pages.TEXT_WIDTH, entry["title"] + pages.new_mark(entry), pages.GOLD,
                                40 if entry["level"] == 2 else 34) + 10
        for block in entry["blocks"]:
            if block["type"] == "grid":
                grid(column, block["rows"])
            elif block.get("lines"):
                line_table(column, block["rows"])
            elif block.get("names"):
                name_table(column, block["rows"])
            elif block.get("levels"):
                nested_list(column, block)
            else:
                if block["type"] == "h3" and page["id"] in SUBSECTIONS:
                    column.marks.append((SHORT.get(block["text"], block["text"]), column.y))
                prose.draw(column, block, entry.get("links", {}))
    return topic["title"], page["label"], page["title"], column
