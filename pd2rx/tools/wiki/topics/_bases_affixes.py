"""Shared by this group's topics."""

import re

import item_database as db

from .. import markup, source
from ..properties import num


def missing(context, *tables):
    """True on a partial data folder, as the wiki tests build; the topic then has no page."""
    folder = context.gen.tables.root / db.DATA / "global/excel"
    return not all((folder / f"{name}.txt").exists() for name in tables)


def empty(ident, title):
    return {"id": ident, "title": title, "kind": "tables", "pages": [],
            "all_page": {"id": f"All {title}", "title": f"All {title}", "wiki_page": "MediaWiki:Sidebar",
                         "sections": []}}


def unlisted(context, page):
    """True when the imported text's checkout lacks this group's wiki page, as the wiki tests' small one does."""
    return context.checkout is not None and page not in source.origins(context.checkout, context.pin)


def charged(context, name, low, high, level):
    """"Level X Skill (Y Charges)" as the game's charged property computes them. `low` below 0 gives -low plus
    level x -low / 8 charges; `high` below 0 raises the skill level with the item level, from `level` to 99."""
    rows = context.gen.tables.table("skills")
    row = next(r for r in rows if name and (r["*Id"] == name or r["skill"].lower() == name.lower()))
    need, low, high = max(1, db.number(row["reqlevel"])), db.number(low), db.number(high)

    def at(item):
        if high > 0:
            return high
        if high < 0:
            return max(1, (item - need) // (max(1, 99 - need) // -high))
        return max(1, min((item - need) // 4 + 1, db.number(row["maxlvl"]) or 20))

    def charges(skill):
        return 5 if not low else low if low > 0 else max(1, min(255, skill * -low // 8 - low))

    def span(a, b):
        return str(a) if a == b else f"[{a}-{b}]"

    levels = at(max(need, level)), at(99)
    shown = context.gen.skills.get(row["*Id"], (name,))[0]
    return f"Level {span(*levels)} {shown} ({span(*map(charges, levels))} Charges)"


def stats(context, cells, level=1):
    """The player lines of one affix, automod, rune or gem: [(code, param, min, max)]. Parts of one damage are one
    line, which context.properties.lines cannot do as it reads one property at a time."""
    cells = [list(cell) for cell in cells if cell[0]]
    found = {cell[0].lower(): cell for cell in cells}
    merged = {}
    if {"pois-min", "pois-max", "pois-len"} <= set(found):
        merged["pois"] = context.properties.lines("dmg-pois", found["pois-len"][3], found["pois-min"][2],
                                                  found["pois-max"][3])
    if {"cold-min", "cold-max"} <= set(found):
        low, high = db.number(found["cold-min"][2]), db.number(found["cold-max"][3])
        merged["cold"] = [f"Adds {low}-{high} Cold Damage"]
    out, chill, poison = [], None, None
    for code, param, low, high in cells:
        code = code.lower()
        kind = code.split("-")[0]
        if code == "cold-len":
            chill = f" ({num(db.number(high) / 25)} second chill)"
        elif code == "pois-len":
            poison = None if "pois" in merged else f"Poison lasts {num(db.number(high) / 25)} Seconds"
        elif kind in merged and code in (f"{kind}-min", f"{kind}-max"):
            out += merged[kind] if code.endswith("min") else []
        elif code == "charged":
            out.append(charged(context, param, low, high, level))
        elif code == "sock":
            out.append(f"Socketed ({param or db.span(low, high)})")
        else:
            out += context.properties.lines(code, param, low, high)
    if chill:
        last = max((i for i, line in enumerate(out) if "Cold" in line), default=None)
        if last is None:
            out.append(chill.strip(" ()"))
        else:
            out[last] += chill
    return out + ([poison] if poison else [])


def table_lines(match):
    """A wiki table as its caption and one list item per row: "Head cell: Head cell, ..."; a "-" cell is left out."""
    caption, rows = [], [[]]
    for line in match[0].split("\n")[1:-1]:
        if line.startswith("|+"):
            caption.append(line[2:].strip())
        elif line.startswith("|-"):
            rows.append([])
        else:
            rows[-1] += [markup.plain(cell) for cell in re.split(r"!!|\|\|", line[1:])]
    head, *body = [row for row in rows if row]
    found = []
    for first, *cells in body:
        named = [f"{name} {cell}" if len(head) > 2 else cell
                 for name, cell in zip(head[1:], cells) if cell not in ("-", "\u2013", "\u2014")]
        found.append(f"* {head[0]} {first}: {', '.join(named)}")
    return "\n".join(caption + found)


def lines(body):
    """[(depth, text)] of a section's wikitext; depth 0 is a paragraph. Notes, templates and formulas are left out."""
    body = re.sub(r"<noinclude>.*?</noinclude>|<math>.*?</math>|\{\{[^{}]*\}\}|__TOC__", "", body, flags=re.S)
    body = re.sub(r"^\{\|.*?^\|\}", table_lines, body, flags=re.S | re.M)
    found = []
    for line in map(markup.plain, body.split("\n")):
        words = line.lstrip("*;: ").strip()
        if words:
            found.append((len(line) - len(line.lstrip("*")), words))
    return found


def intro(context, page, sections, closing):
    """The wiki's explanations, [(heading, wikitext)], and the heading that the tables of the page stand under."""
    found = []
    for heading, body in sections:
        blocks = [{"depth": depth, **context.notes(page, heading, [words])[0]}
                  for depth, words in lines(context.corrected(page, heading, body))]
        found.append({"heading": heading, "blocks": blocks})
    return found + [{"heading": closing, "blocks": []}]
