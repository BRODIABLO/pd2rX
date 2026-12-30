"""Skill entries: icon and facts, the per-level tables, synergies, notes and changelog."""

import re
from html import escape

from .page import CORRECTED, changelog, mark, notes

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


def tables(entry):
    """One table per run of levels: ours with the wiki's rows of the same levels, then the others."""
    imported = entry.get("imported", {}).get("rows", [])
    replaced = {row["label"] for row in imported if row.get("replaced_by_pd2rx")}
    groups = {}
    for row in entry["rows"]:
        look = CORRECTED if row["label"] in replaced else ""
        groups.setdefault((1, len(row["values"])), []).append((row, look))
    for row in imported:
        if not row.get("replaced_by_pd2rx"):
            groups.setdefault((row["start"], len(row["values"])), []).append((row, mark(row)))
    out = []
    for (start, count), rows in groups.items():
        head = "".join(f"<th>{level}</th>" for level in range(start, start + count))
        body = "".join(f'<tr><th{look}>{escape(row["label"])}</th>'
                       + "".join(f"<td{look}>{escape(value)}</td>" for value in row["values"]) + "</tr>"
                       for row, look in rows)
        out.append(f'<div class="scroll"><table class="wt"><tr><th>{"Level" if start else "Hard Level"}</th>{head}</tr>'
                   f"{body}</table></div>")
    return "".join(out)


def render(page, entry, icon):
    page.heading(HEADING, entry["name"], entry=True)
    facts = entry.get("imported", {}).get("facts", [])
    line = "<li{}><b>{}:</b> {}</li>"
    first = [line.format(mark(f), escape(f["label"]), escape(f["value"])) for f in facts
             if f["label"] == "Required Skills"]
    rest = [line.format(mark(f), escape(f["label"]), escape(f["value"])) for f in facts
            if f["label"] != "Required Skills"]
    text = re.sub(r"(^|\. )([a-z])", lambda m: m[1] + m[2].upper(), entry["description"])
    page.add(f'<div class="sk"><img src="{icon}" alt=""><ul>', line.format("", "Description", escape(text)),
             line.format("", "Required Level", entry["required_level"]), *first, "</ul></div>")
    if rest:
        page.add("<ul>", *rest, "</ul>")
    page.add(tables(entry), notes(entry))
    bonuses = [f'<li>{escape(s["skill"] + ": " if s["skill"] else "")}{escape(s["effect"])}</li>'
               for s in entry["synergies"]]
    bonuses += [f'<li{mark(s)}>{escape(s["text"])}</li>' for s in entry.get("imported", {}).get("synergies", [])]
    if bonuses:
        page.add(f'<p><b>{escape(entry["name"])} Receives Bonuses From:</b></p><ul>', *bonuses, "</ul>")
    page.add(changelog(entry))
