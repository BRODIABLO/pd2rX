"""The Breakpoints tables in a shape both pages can draw.

The wiki puts one column per frame count, up to 65 of them: in game such a table shrinks until nothing is readable. Each
row lists its values with their frames instead: "7 (18)" is 7 of the stat for 18 frames.
"""

PAIRS = 4  # a two-row table of a hundred columns stands on end as this many pairs of columns
STATS = {"Faster Cast Rate": "FCR", "Faster Hit Recovery": "FHR", "Faster Block Rate": "FBR"}  # the others are total attack speed
WEAPONS = {"1H Melee": "1H", "2H Spear": "2H spear", "Other 2H Melee": "2H other", "Crossbow": "Xbow"}
SHORT = {**WEAPONS, "1H Swinging, Bow": "1H swing, bow", "1H Thrusting": "1H thrust", "1H Swinging": "1H swing",
         "Other 1H Melee": "1H other", "1H Melee, Dual-Wield": "1H, dual", "Other Melee": "Other"}


def run(row):
    """The columns of the frame counts in a header row: the longest descending run of whole numbers, five or more."""
    best, now = [], []
    for at, cell in enumerate(row):
        if not cell.isdigit():
            now = []
        elif now and int(row[now[-1]]) - 1 == int(cell):
            now.append(at)
        else:
            now = [at]
        best = max(best, now, key=len)
    return best if len(best) >= 5 else []


def split_rows(rows):
    """(the first frame row, the row under it, [(a row's labels, its "value (frames)" text)])."""
    first = next((at for at, row in enumerate(rows) if run(row)), None)
    if first is None:
        return None
    columns = run(rows[first])
    start, body, frames = columns[0], [], rows[first]
    for row in rows[first + 1:]:
        if run(row):  # a heading repeated further down
            frames = row
            continue
        text = ", ".join(f"{row[at]} ({frames[at]})" for at in columns if row[at].lstrip("-").isdigit())
        if text:  # a row without a value says nothing: the repeated headings and the empty rows
            body.append((row[:start], text))
    return rows[first], rows[first + 1] if first + 1 < len(rows) else [], body


NOTE = {"type": "p", "text": 'In the tables of frames, each value is followed by its frames: "7 (18)" means that 7 of '
        "the stat gives 18 frames."}


WEAPON_NOTE = {"type": "p", "text": "The weapon columns hold weapon thresholds: weapon IAS - WSM. A high "
               "threshold can be blank."}


def table(head, body):
    return {"type": "table", "rows": [head, *body]}


def thresholds(section, frames, under, body):
    """The blocks for one frame table."""
    start = run(frames)[0]
    stat = f"{STATS.get(section, 'TAS')} needed (frames)"
    heads = frames[:start]
    if section == "OSkill Wereform":
        return per_class(heads, under, stat, body)
    if section == "Wereform":
        heads = ["Animation", *(WEAPONS.get(name, name) for name in frames[1:start])]
    used = [at for at in range(start) if any(labels[at] for labels, _ in body)]
    return [table([*(heads[at] for at in used), stat], [[*(labels[at] for at in used), text] for labels, text in body])]


def per_class(classes, weapons, stat, body):
    """One table per class. The first heading row names the class over each of its columns, the next one the weapon."""
    groups, out = {}, []
    for at in range(1, len(classes)):
        if classes[at]:
            groups.setdefault(classes[at], []).append(at)
    for name, columns in groups.items():
        rows = [[labels[0], *(labels[at] for at in columns), text] for labels, text in body
                if any(labels[at] for at in columns)]
        head = ["Animation", *(SHORT.get(weapons[at], weapons[at]) for at in columns), stat]
        out += [{"type": "h3", "text": name.replace("WWT", "weapon thresholds")}, table(head, rows)]
    return out


def pairs(rows):
    """A table of two long rows, on end."""
    (name, *values), (other, *results) = rows
    # the wiki ends a table of diminishing returns at infinity, which no value reaches
    found = [pair for pair in zip(values, results) if pair[0] != "any"]
    height = -(-len(found) // PAIRS)
    found += [("", "")] * (height * PAIRS - len(found))
    head = [name, "Gives"] * PAIRS
    return [table(head, [[cell for i in range(PAIRS) for cell in found[i * height + y]] for y in range(height)])]


def reshape(section, rows):
    if len(rows) == 2 and len(rows[0]) > 12:
        return pairs(rows)
    found = split_rows(rows)
    if found:
        return thresholds(section, *found)
    used = [at for at in range(len(rows[0])) if any(row[at] for row in rows)]
    rows = [[row[at] for at in used] for row in rows]
    if len(rows) > 2 and rows[0][0] == rows[1][0]:  # a caption row over the row that names the columns
        rows = rows[1:]
    return [{"type": "table", "rows": rows}]


# a table of more columns than rows, which would not fit the page: it stands on end
ON_END = ("Critical Damage", "Player Count", "Crushing Blow Efficiency")


def upright(blocks):
    return [{**block, "rows": [list(row) for row in zip(*block["rows"])]}
            if block["type"] == "table" and len(block["rows"][0]) > 5 and block["rows"][0][0].startswith(ON_END)
            else block for block in blocks]


def compact(section, blocks):
    # the first table of frames of each page of Breakpoints says how to read them
    out = [NOTE] if section in ("Faster Cast Rate", "Wereform", "OSkill Wereform") else []
    if section in ("Wereform", "OSkill Wereform"):
        out.append(WEAPON_NOTE)
    for block in blocks:
        if block["type"] != "table":
            out.append(block)
            continue
        # the game's text uses "-", and its font has no infinity sign
        rows = [[cell.replace("\u2011", "-").replace("\u221e", "any") for cell in row] for row in block["rows"]]
        out += reshape(section, rows)
    return out
