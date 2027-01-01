"""Table rows: one heading and table per group; an entry is one row."""

from html import escape

from .page import new_mark, next_note, next_release

HEADING = 3


def key(entries):
    return ""


def order(entries):
    return entries


def render(page, entry, picture):
    if entry.get("first"):
        page.heading(HEADING, entry["group"])
        page.add(*(f"<p>{escape(note)}</p>" for note in entry["notes"]),
                 '<table class="wt"><tr>' + "".join(f"<th>{escape(title)}</th>" for title, _ in entry["head"]) + "</tr>")
    new = " " + next_note("new.") if entry.get("released_new") else ""
    was = entry.get("released_row", [])
    marks = ["" if old is None else next_release(old) for old in was] or [""] * len(entry["row"])
    page.add("<tr>" + "".join(f"<td>{escape(cell)}{'' if i else new_mark(entry)}{marks[i]}{'' if i else new}</td>"
                              for i, cell in enumerate(entry["row"])) + "</tr>")
    if entry.get("last"):
        page.add("</table>")
