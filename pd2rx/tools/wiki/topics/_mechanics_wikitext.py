"""The imported wikitext as the blocks the prose renderers draw: paragraphs, lists, headings and tables.

A block is {"type": "p", "text"}, {"type": "ul" | "ol", "items", "depth"}, {"type": "h3", "text"} or
{"type": "table", "rows"}. Text keeps the prose markup: [[page|label]], [address label] and **bold**.
"""

import re

HEADING = re.compile(r"(={2,6})\s*(.+?)\s*\1\s*")
TITLE = re.compile(r"=\s*([^=].*?)\s*=")  # a level 1 heading: the wiki opens a part of a page with it
ITEM = re.compile(r"([*#]+)\s*(.*)")
LINK = re.compile(r"\[\[([^\]|]*)(?:\|([^\]]*))?\]\]")
# anchors the wiki no longer has: where its reader is meant to land
DEAD_ANCHORS = {("Game Mechanics", "behavior of -enemy resists"): "reducing resistances"}


def sections(text):
    """[(heading level, name, body)] in page order; the text before the first heading has level 0 and no name.
    A body ends at the next heading of any level."""
    found = [[0, None, []]]
    for line in text.split("\n"):
        heading = HEADING.fullmatch(line)
        if heading and len(heading[1]) <= 3:
            found.append([len(heading[1]), inline(heading[2]), []])
        else:
            found[-1][2].append(line)
    return [(level, name, "\n".join(lines)) for level, name, lines in found]


def retarget(text, moved):
    """Links to a section that stands on another of our pages than the wiki's, pointed at that page.

    `moved` is {(wiki page, section name in lower case): our page}. It has to run before `link` drops the section."""
    def to(match):
        target, _, section = match[1].partition("#")
        title = target.replace("_", " ").strip()
        section = section.replace("_", " ").strip().lower()
        page = moved.get((title, DEAD_ANCHORS.get((title, section), section)))
        return f"[[{page}|{(match[2] or match[1]).strip()}]]" if page else match[0]
    return LINK.sub(to, text)


def link(match):
    """A link to a page by its title, without the section; one inside its own page is only its label."""
    target = match[1].split("#")[0].replace("_", " ").strip()
    label = (match[2] or match[1]).strip()
    if not target:
        return label
    return f"[[{target}]]" if label == target else f"[[{target}|{label}]]"


def inline(text):
    text = re.sub(r"'''(.+?)'''", r"**\1**", text)
    text = re.sub(r"</?span\b[^<>]*>", "", text.replace("''", ""))  # colour only: it adds no space
    text = re.sub(r"<br\s*/?>|</?[a-z][^<>]*>|__[A-Z]+__", " ", text)
    text = re.sub(r"\{\{[^{}]*\}\}", "", LINK.sub(link, text))
    return " ".join(text.replace("&nbsp;", " ").split())


def cells(line):
    """[(colspan, rowspan, text)] of one "|" or "!" line."""
    mark = "!!|\\|\\|" if line.startswith("!") else "\\|\\|"
    out = []
    for cell in re.split(mark, line[1:]):
        attributes, pipe, rest = cell.partition("|")
        if not pipe or "[[" in attributes or "{{" in attributes:
            attributes, rest = "", cell
        spans = [re.search(rf"{name}\s*=\s*\"?(\d+)", attributes) for name in ("colspan", "rowspan")]
        out.append((*(int(span[1]) if span else 1 for span in spans), inline(rest)))
    return out


def table(lines):
    """The rows of one table, every row as wide as the widest; a spanned cell repeats in each place it covers."""
    raw = [[]]
    for line in (line.strip() for line in lines):
        if line.startswith("|-"):
            raw.append([])
        elif line.startswith(("|+", "{|")):
            continue
        elif line.startswith(("|", "!")):
            raw[-1] += cells(line)
        elif line and raw[-1]:
            across, down, text = raw[-1][-1]
            raw[-1][-1] = (across, down, f"{text} {inline(line)}".strip())
    grid = {}
    for y, row in enumerate(row for row in raw if row):
        x = 0
        for across, down, text in row:
            while (y, x) in grid:
                x += 1
            grid.update({(y + j, x + i): text for i in range(across) for j in range(down)})
            x += across
    height, width = (max(key[i] for key in grid) + 1 for i in (0, 1)) if grid else (0, 0)
    return [[grid.get((y, x), "") for x in range(width)] for y in range(height)]


def blocks(body):
    body = re.sub(r"(?s)<!--.*?-->|</?noinclude>", "", body)
    out, last, held = [], None, None  # held: the lines of the table being read
    boxed = False  # inside a "non-table": a collapsed box the wiki builds from a table; its content draws as text
    for line in body.split("\n"):
        line = line.strip()
        if held is None:
            if line.startswith("{|") and "non-table" in line:
                boxed, last = True, None
                continue
            if boxed and line in ("|}", "|-", "|"):
                boxed, last = line != "|}", None
                continue
            if boxed and line.startswith("|+"):
                out.append({"type": "h3", "text": inline(line[2:])})
                last = None
                continue
        indented = line.startswith((":", ";"))
        if indented and ITEM.fullmatch(line.lstrip(":; ")):
            line, indented = line.lstrip(":; "), False
        if held is not None or line.startswith("{|"):
            held = (held or []) + [line]
            if line.startswith("|}"):
                rows = table(held[:-1])
                out += [{"type": "table", "rows": rows}] if rows else []
                held, last = None, None
            continue
        heading, item = HEADING.fullmatch(line), ITEM.fullmatch(line)
        title = TITLE.fullmatch(line)
        if not line:
            last = None
        elif heading:
            out.append({"type": "h3", "text": inline(heading[2])})
            last = None
        elif title:  # bold: as a heading it would stand in Contents, numbered as part of the section before it
            out.append({"type": "p", "text": f"**{inline(title[1])}**"})
            last = None
        elif item:
            kind, depth = "ol" if item[1][-1] == "#" else "ul", len(item[1]) - 1
            if not (last and last["type"] == kind and last["depth"] == depth):
                last = {"type": kind, "items": [], "depth": depth}
                out.append(last)
            last["items"].append(inline(item[2]))
        else:
            text = inline(line.lstrip(":;"))
            if not text:
                continue
            if last and last["type"] == "p" and not indented and not last.get("indented"):
                last["text"] += f" {text}"
            else:
                last = {"type": "p", "text": text, **({"indented": True} if indented else {})}
                out.append(last)
    for block in out:
        block.pop("indented", None)
    return out
