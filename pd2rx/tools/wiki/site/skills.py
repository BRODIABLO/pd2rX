"""Skill entries: icon and facts, the per-level tables, synergies, notes and changelog."""

import re
from html import escape

from .. import pd2r
from .page import CORRECTED, changelog, fact_mark, mark, new_mark, next_note, next_release, notes

HEADING = 2


def key(entries):
    """What the colors mean; dimmed text is named only while there is some."""
    values = (x for e in entries for kind in ("facts", "rows", "synergies", "notes")
              for x in e.get("imported", {}).get(kind, []))
    dimmed = "" if all(x.get("checked", True) for x in values) else \
        " Dimmed text comes from the PD2 wiki and is not checked yet."
    return f'<p>Rows in <span class="fix">green</span> are corrected for pd2rX.{dimmed}</p>'


def order(entries):
    return sorted(entries, key=lambda e: e.get("imported", {}).get("order", len(entries)))


def new_row(row):
    """The mark of a row the latest release lacks, or of one with other values in it."""
    if "released" not in row:
        return ""
    return next_release(None) if row["released"] is None else ' <span class="next">next release</span>'


def row_mark(row):
    """Once on the label; each changed value names PD2R's itself."""
    return new_mark(row) or (pd2r.was("") if row.get("pd2r_changed") else "")


def released(row, index):
    values = row.get("released")
    return "" if not values or values[index] is None else next_release(values[index])


def tables(entry):
    """One table per run of levels: ours with the wiki's rows of the same levels, then the others."""
    imported = entry.get("imported", {}).get("rows", [])
    replaced = {row["label"] for row in imported if row.get("replaced_by_pd2rx")}
    groups = {}
    for row in entry["rows"]:
        look = CORRECTED if row["label"] in replaced else ""
        groups.setdefault((row.get("start", 1), len(row["values"])), []).append((row, look))
    for row in imported:
        if not row.get("replaced_by_pd2rx"):
            groups.setdefault((row["start"], len(row["values"])), []).append((row, mark(row)))
    out = []
    for (start, count), rows in groups.items():
        head = "".join(f"<th>{level}</th>" for level in range(start, start + count))
        body = "".join(f'<tr><th{look}>{escape(row["label"])}{new_row(row)}{row_mark(row)}</th>'
                       + "".join(f"<td{look}>{escape(value)}{released(row, i)}</td>"
                                 for i, value in enumerate(row["values"])) + "</tr>"
                       for row, look in rows)
        out.append(f'<div class="scroll"><table class="wt"><tr><th>{"Level" if start else "Hard Level"}</th>{head}</tr>'
                   f"{body}</table></div>")
    return "".join(out)


def render(page, entry, icon):
    page.heading(HEADING, entry["name"], entry=True)
    fixed = entry.get("fixed", [])  # ours, the same at every level; the wiki's line of the same label gives way
    ours = {f["label"] for f in fixed}
    facts = [f for f in entry.get("imported", {}).get("facts", []) if f["label"] not in ours]
    line = "<li{}><b>{}:</b> {}</li>"
    first = [line.format(mark(f), escape(f["label"]), escape(f["value"])) for f in facts
             if f["label"] == "Required Skills"]
    rest = [line.format(mark(f), escape(f["label"]), escape(f["value"])) for f in facts
            if f["label"] != "Required Skills"]
    was = {name: next_release(old) for name, old in entry.get("released_facts", {}).items()}
    if entry.get("released_new"):
        page.add(next_note(f"{entry['name']} is new."))
    text = re.sub(r"(^|\. )([a-z])", lambda m: m[1] + m[2].upper(), entry["description"])
    page.add(f'<div class="sk"><img src="{icon}" alt=""><ul>', line.format("", "Description", escape(text) + was.get("description", "")),
             line.format("", "Required Level", f'{entry["required_level"]}{was.get("required_level", "")}{fact_mark(entry, "required_level")}'),
             *first, "</ul></div>")
    rest = [line.format("", escape(f["label"]), escape(f["value"])
                        + (next_release(f["released"]) if "released" in f else "") + new_mark(f)) for f in fixed] + rest
    if rest:
        page.add("<ul>", *rest, "</ul>")
    page.add(tables(entry), notes(entry))
    bonuses = [f'<li>{escape(s["skill"] + ": " if s["skill"] else "")}{escape(s["effect"])}'
               f'{next_release(s["released"]) if "released" in s else ""}{new_mark(s)}</li>'
               for s in entry["synergies"]]
    bonuses += [f'<li{mark(s)}>{escape(s["text"])}</li>' for s in entry.get("imported", {}).get("synergies", [])]
    if bonuses:
        page.add(f'<p><b>{escape(entry["name"])} Receives Bonuses From:</b></p><ul>', *bonuses, "</ul>")
    for gone in entry.get("released_only", []):
        page.add(next_note(f"\"{gone}\" is removed."))
    page.add(changelog(entry))
