"""Set pages: one entry per set, with its items and its bonuses."""

import re

from .. import markup
from .runewords import intro
from .uniques_sets import (POINTER, absent, alt_skins, block, clean, enabled, has_items, lines, mark_alt_skins,
                           name_of, topic, wiki_bodies)

ORDER = 302
COMMON = ("Arctic Gear|Hsarus' Defense|Berserker's Arsenal|Cleglaw's Brace|Infernal Tools|Death's Disguise|"
          "Sigon's Complete Steel|Isenhart's Armory|Civerb's Vestments|Cathan's Traps|Angelic Raiment|Vidala's Rig|"
          "Arcanna's Tricks|Iratha's Finery|Milabrega's Regalia|Tancred's Battlegear").split("|")
UNCOMMON = ("Cow King's Leathers|Sander's Folly|Hwanin's Majesty|Orphan's Call|The Disciple|Naj's Ancient Vestige|"
            "Sazabi's Grand Tribute|Heaven's Brethren|Bul-Kathos' Children").split("|")
PAGES = (("Normal", "Common"), ("Exceptional", "Uncommon"), ("Elite", "Class-Focused"))


def page_of(name):
    return "Normal" if name in COMMON else "Exceptional" if name in UNCOMMON else "Elite"


def bonuses(context, row, columns, pieces):
    return [f"{text} ({pieces})" for text in lines(context, row, columns)]


def set_notes(body):
    """The wiki's sentences about a set: its prose outside the item boxes and the bonus tables."""
    found = []
    for line in re.sub(r"\{\|.*?\n\|\}", "", body, flags=re.S).split("\n"):
        if not line.lstrip().startswith(("*", "=", "<", "[[", "{", "|", "!")):
            text = POINTER.sub("", re.sub(r"^Notes?:\s*", "", markup.plain(line)))
            if len(text) > 12:
                found.append(text)
    return found


def item(context, row, members):
    """One piece; "add func" says what turns its own bonuses on: blank nothing, 1 a named other piece, 2 a count."""
    out = block(context, row, row["item"])
    others = [name_of(context.gen, other) for other in members if other is not row]
    for i in range(1, len(members)):  # a column for more pieces than the set has never applies
        columns = [(f"aprop{i}{k}", f"apar{i}{k}", f"amin{i}{k}", f"amax{i}{k}") for k in "ab"]
        if row["add func"] == "2":
            out["bonuses"] += bonuses(context, row, columns, f"{i + 1} items")
        elif row["add func"] == "1":
            out["bonuses"] += bonuses(context, row, columns, f"with {others[i - 1]}")
        else:
            out["lines"] += lines(context, row, columns)
    return out


def build(context):
    if not has_items(context):
        return absent()
    table = context.gen.tables.table
    members = {}
    for row in table("setitems"):
        if enabled(row):
            members.setdefault(row["set"], []).append(row)
    found = {page: [] for page, _ in PAGES}
    bodies = {}
    skinned = alt_skins(context)
    for row in table("sets"):
        if row["index"] not in members:
            continue
        name = clean(context.gen.tr(row["name"]))
        total = []
        for i in range(2, 6):
            total += bonuses(context, row, [(f"PCode{i}{k}", f"PParam{i}{k}", f"PMin{i}{k}", f"PMax{i}{k}")
                                            for k in "ab"], f"{i} items")
        total += bonuses(context, row, [(f"FCode{i}", f"FParam{i}", f"FMin{i}", f"FMax{i}")
                                        for i in range(1, 9)], "full set")
        pieces = members[row["index"]]
        blocks = [item(context, piece, pieces) for piece in pieces]
        blocks.append({"title": "Set bonuses", "level": 0, "meta": [], "lines": [], "bonuses": total})
        page = page_of(name)
        if page not in bodies:
            bodies[page] = wiki_bodies(context, page, 3)
        entry = {"name": name, "corrections": context.corrections(page, name), "blocks": blocks}
        if name in bodies[page]:
            body = context.corrected(page, name, bodies[page][name])
            entry["imported"] = {"notes": context.notes(page, name, set_notes(body)), "changelog": []}
        mark_alt_skins(context, entry, skinned)
        found[page].append(entry)
    out = topic("sets", "Set Items", "All Set Items", [(page, label, found[page]) for page, label in PAGES])
    for page in out["pages"]:
        page["title"] = f"{page['label']} Sets"  # the site says "This page lists all <title>"
        text = context.page(page["id"])
        if text is not None:
            page["imported_intro"] = intro(context, page["id"], text)
    return out
