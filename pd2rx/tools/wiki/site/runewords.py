"""Runeword entries: the item box, the table of each item class, notes and changelog."""

from html import escape

from .. import markup, pd2r
from .page import changelog, fact_mark, mark, new_mark, next_note, next_release, notes

HEADING = 3
# itemtypes.txt names in the words of the wiki; any other name is shown as it is.
WORDS = {"Armor": "Chests", "Missile": "Quivers", "Any Shield": "Shields", "Helm": "Helms", "Weapon": "Weapons",
         "Melee Weapon": "Melee Weapons", "Missile Weapon": "Missile Weapons", "Hand to Hand": "Claws",
         "Hand to Hand 2": "Claws", "Knife": "Daggers", "Paladin Item": "Paladin Items",
         "Sorceress Item": "Sorceress Items", "Staff": "Staves", "Thrown Weapon": "Throwing Weapons",
         "Throwing Axe": "Throwing Axes", "Throwing Knife": "Throwing Knives", "Scythe Type": "Scythes",
         "Grimoire": "Grimoires"}
WITHIN = {"Weapon": None, "Thrown Weapon": ("Throwing Axe", "Throwing Knife", "Javelin")}  # None: every other name


def kinds(names):
    """The item classes a player reads: no repeats, and no class that a wider one already names."""
    covered = set()
    for wide in (name for name in names if name in WITHIN):
        covered |= set(names) - {wide} if WITHIN[wide] is None else set(WITHIN[wide])
    words = [WORDS.get(name) or (name if name.endswith("s") else name + "s") for name in names if name not in covered]
    return ", ".join(dict.fromkeys(words))


def key(entries):
    return ""


def order(entries):
    """The wiki's order; a runeword the wiki lacks goes after the last one of its level or below."""
    known = sorted((e for e in entries if "imported" in e), key=lambda e: e["imported"]["order"])
    for entry in sorted((e for e in entries if "imported" not in e), key=lambda e: e["required_level"]):
        at = [i for i, other in enumerate(known, 1) if other["required_level"] <= entry["required_level"]]
        known.insert(max(at, default=0), entry)
    return known


def table(variant):
    lines = [x["text"] for x in variant["lines"]]
    rows = variant.get("compared") or [{"before": "", "lines": [i]} for i in range(len(lines))]
    both = any(row["before"] for row in rows)
    released = [next_release(x["released"]) if "released" in x else "" for x in variant["lines"]]
    out = ["<tr><th>Before (LoD)</th><th>pd2rX</th></tr>" if both else "<tr><th>New</th></tr>"]
    for row in rows:
        before = row["before"]
        ours = [lines[i] for i in row.get("lines", [])]
        after = " ".join(ours or [row.get("wiki", "")])
        changed = "removed" in row or any(read(before) != read(pd2r.plain(after))
                                          for read in (markup.numbers, markup.key))
        if "removed" in row:
            cell = '<td class="n">Removed</td>'
        elif ours:
            cell = f'<td{" class=n" if changed else ""}>{"<br>".join(escape(lines[i]) + released[i] for i in row["lines"])}</td>'
        else:
            look = mark(row) or (" class=n" if changed else "")
            cell = f'<td{look}>{escape(row["wiki"])}{"" if row["checked"] else " (not checked)"}</td>'
        out.append("<tr>" + (f'<td{" class=o" if changed else ""}>{escape(before)}</td>' if both else "") + cell + "</tr>")
    return f'<table class="wt">{"".join(out)}</table>'


def was(facts, name):
    """The mark of a fact the latest release gives otherwise."""
    if name not in facts:
        return ""
    old = facts[name]
    return next_release(" • ".join(old) if isinstance(old, list) else old)


def types_were(variant, facts):
    if "released_split" in variant:
        return next_release("separate versions for " + " and ".join(map(kinds, variant["released_split"])))
    old = variant.get("released_types")
    if old:
        excluded = f' (not {kinds(old["excluded"])})' if old["excluded"] else ""
        return next_release(f'{facts.get("sockets", "")} {kinds(old["types"])}{excluded}'.strip())
    return was(facts, "sockets")


def pd2r_types(variant, entry):
    """The token of item classes that PD2R gives otherwise."""
    if "pd2r_types" not in variant:
        return fact_mark(entry, "sockets")
    said = []
    for old in variant["pd2r_types"]:
        excluded = f' (not {kinds(old["excluded"])})' if old["excluded"] else ""
        sockets = entry.get("pd2r_facts", {}).get("sockets", entry["sockets"])
        said.append(f'{sockets}-Socket {kinds(old["types"])}{excluded}')
    return pd2r.was(escape(" and ".join(said)))


def render(page, entry, icon):
    page.heading(HEADING, entry["name"], entry=True)
    facts = entry.get("released_facts", {})
    if entry.get("released_new"):
        page.add(next_note(f"{entry['name']} is new."))
    for variant in entry["variants"]:
        excluded = f' (not {escape(kinds(variant["excluded"]))})' if variant["excluded"] else ""
        page.add(f'<div class="box"><p><b>{entry["sockets"]}-Socket {escape(kinds(variant["types"]))}</b>{excluded}{types_were(variant, facts)}{new_mark(variant)}{pd2r_types(variant, entry)}</p>'
                 f'<p><b>{escape(" • ".join(entry["runes"]))}</b>{was(facts, "runes")}{fact_mark(entry, "runes", " • ".join)}</p>'
                 f'<p><b>Required Level:</b> {entry["required_level"]}{was(facts, "required_level")}{fact_mark(entry, "required_level")}</p></div>', table(variant))
        if variant.get("new"):
            page.add(next_note("this item class is new."))
        for line in variant.get("released_only", []):
            page.add(next_note(f"\"{line}\" is removed."))
    for types in entry.get("released_variants", []):
        page.add(next_note(f"the {kinds(types)} version is removed."))
    page.add(notes(entry), changelog(entry))
