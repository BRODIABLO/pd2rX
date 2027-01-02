"""What differs from PD2R, noted on the content file (BRODIABLO/Diablo#2221).

The reference is the builder of this checkout run on the tables of the PD2R commit pd2rX is merged up to
(`upstream` in `pd2rx/customizations.toml`), and what the builder shows is compared, not table cells. A text with other
numbers or words gets `{{pd2r:<PD2R's text>}}`, a text PD2R lacks `{{pd2rx:new}}`. Names, titles and labels never get a
token: an entry, variant, row or table PD2R lacks has "pd2r_new", a number or list that is no text is in "pd2r_facts",
a skill row with another value has "pd2r_changed", and an entry lists what only PD2R has in "pd2r_removed".
"""

import json
import re
import shutil
import tempfile
import tomllib
from pathlib import Path

from . import content, markup, snapshot

# The switch of the marks, on the website and in game.
MARKS = True
REGISTER = "pd2rx/customizations.toml"
NEW = "{{pd2rx:new}}"
# Group 1 is PD2R's text: "" for "changed" with no text to show, None for "new".
TOKEN = re.compile(r"\{\{(?:pd2rx:new|pd2r:(.*?))\}\}", re.DOTALL)
# fields that say which thing this is, that no table gives (see `marks.numbers`) or that no page shows
SAME = {"name", "title", "label", "heading", "group", "skill", "key", "head", "source", "covers", "value",
        "depth", "compared", "imported", "corrections", "icon_frame", "skill_id", "checking", "links", "alt_skin"}
FACTS = {"runes"}  # lists of words that are no lines of text


def was(text):
    return f"{{{{pd2r:{text}}}}}"


def plain(text):
    """`text` without its tokens."""
    return TOKEN.sub("", text)


def ref(root):
    return tomllib.loads((Path(root) / REGISTER).read_text(encoding="utf-8"))["upstream"]


def reference(root, checkout=None):
    """The content file of PD2R's tables, built by this builder with our wiki files. `checkout` is the imported text,
    with our corrections as in our build, so that only what comes from the tables differs."""
    root = Path(root)
    with tempfile.TemporaryDirectory(prefix="pd2rx-pd2r-") as folder:
        folder = snapshot.unpack(root, ref(root), Path(folder))
        for ours in (root / "pd2rx").glob("*"):  # what topics may read besides the tables
            if ours.name == "wiki":
                shutil.copytree(ours, folder / "pd2rx" / ours.name, dirs_exist_ok=True)
            elif ours.name.startswith("customizations"):
                (folder / "pd2rx").mkdir(exist_ok=True)
                (shutil.copytree if ours.is_dir() else shutil.copy)(ours, folder / "pd2rx" / ours.name)
        if checkout is None:
            return content.build(folder, [])[0]
        pin = (folder / "pd2rx/wiki/pin.txt").read_text(encoding="utf-8").strip()
        return content.build(folder, content.load_corrections(folder / "pd2rx/wiki/corrections"), checkout, pin)[0]


def paired(ours, theirs, *keys):
    """([index in `theirs` or None for each of `ours`], [indexes of `theirs` left over]), the earlier keys first."""
    found, free = [None] * len(ours), list(range(len(theirs)))
    for key in keys:
        wanted = [key(x) for x in theirs]
        for i, item in enumerate(ours):
            if found[i] is None:
                found[i] = next((j for j in free if wanted[j] == key(item)), None)
                if found[i] is not None:
                    free.remove(found[i])
    return found, free


def same(a, b):
    """Wording alone ("by 5%" and "5%") is no difference."""
    return a == b or markup.numbers(a) == markup.numbers(b) and markup.key(a) == markup.key(b)


def text(ours, theirs):
    if theirs is None:
        return ours + NEW if ours else ours
    return ours if same(ours, str(theirs)) else ours + was(theirs)


def words(line):
    return line["text"] if isinstance(line, dict) else line


def lines(ours, theirs, removed):
    """Lines, as strings or {text}: paired by equal text, then without numbers, then the rest in order."""
    found, free = paired(ours, theirs, words, lambda x: markup.key(words(x)))
    for i, j in enumerate(found):
        if j is None and free:
            found[i] = free.pop(0)
    removed += [words(theirs[j]) for j in free]
    out = []
    for line, j in zip(ours, found):
        marked = text(words(line), None if j is None else words(theirs[j]))
        out.append({**line, "text": marked} if isinstance(line, dict) else marked)
    return out


def ident(item):
    return next((item[k] for k in ("label", "title", "skill", "effect", "heading") if item.get(k)), "")


def things(ours, theirs, removed):
    """Dicts of a list: rows by label, synergies by skill, tables by title, anything else by these or its place."""
    found, free = paired(ours, theirs, ident)
    removed += [ident(theirs[j]) for j in free if ident(theirs[j])]
    return [{**item, "pd2r_new": True} if j is None else record(item, theirs[j], removed)
            for item, j in zip(ours, found)]


def variants(ours, theirs, removed):
    """Runeword variants: paired with every PD2R variant that has one of their item types."""
    used, out = set(), []
    for variant in ours:
        olds = [i for i, old in enumerate(theirs) if set(old["types"]) & set(variant["types"])]
        used.update(olds)
        if not olds:
            out.append({**variant, "pd2r_new": True})
            continue
        said = list({x["text"]: x for i in olds for x in theirs[i]["lines"]}.values())
        marked = {**variant, "lines": lines(variant["lines"], said, removed)}
        first = theirs[olds[0]]
        if len(olds) > 1 or (first["types"], first["excluded"]) != (variant["types"], variant["excluded"]):
            marked["pd2r_types"] = [{"types": theirs[i]["types"], "excluded": theirs[i]["excluded"]} for i in olds]
        out.append(marked)
    removed += [", ".join(old["types"]) for i, old in enumerate(theirs) if i not in used]
    return out


def cell(ours, theirs, removed):
    """A table cell: a text or a list of texts."""
    if theirs is None:
        return [*ours[:-1], ours[-1] + NEW] if isinstance(ours, list) and ours else text(ours, None)
    if isinstance(ours, list):
        return lines(ours, theirs if isinstance(theirs, list) else [theirs], removed)
    return text(ours, ", ".join(theirs) if isinstance(theirs, list) else theirs)


def first(row):
    return " ".join(row[0]) if isinstance(row[0], list) else str(row[0])


def table(ours, theirs, head, their_head, removed):
    """Rows of cells: paired by the whole row, then the first cell, then its words; columns by their heading."""
    found, free = paired(ours, theirs, json.dumps, first, lambda row: markup.key(first(row)))
    removed += [first(theirs[j]) for j in free]
    out = []
    for row, j in zip(ours, found):
        if j is None:
            out.append([cell(row[0], None, removed), *row[1:]])
            continue
        old = theirs[j]
        if len(head) == len(their_head):
            columns = range(len(row))
        else:
            columns = [their_head.index(h) if h in their_head else None for h in head]
        out.append([cell(value, None if c is None or c >= len(old) else old[c], removed)
                    for value, c in zip(row, columns)])
    return out


def blocks(ours, theirs, removed):
    """An entry's blocks of text, lists and tables: paired by kind, the heading above and the table's head row."""
    def headed(found):
        heading, out = "", []
        for block in found:
            heading = block["text"] if block["type"] == "h3" else heading
            out.append((block["type"], heading, block.get("rows", [None])[0], block))
        return out

    old = headed(theirs)
    found, free = paired(headed(ours), old, lambda x: json.dumps(x[3]), lambda x: json.dumps(x[:3]),
                         lambda x: json.dumps([x[0], x[2]]))
    removed += [" / ".join(old[j][2]) for j in free if old[j][2]]
    out = []
    for block, j in zip(ours, found):
        before = {} if j is None else old[j][3]
        if "rows" in block:
            head, their_head = block["rows"][0], before.get("rows", [[]])[0]
            block = {**block, "rows": [head, *table(block["rows"][1:], before.get("rows", [[]])[1:], head, their_head,
                                                    removed)]}
        elif "items" in block:
            block = {**block, "items": lines(block["items"], before.get("items", []), removed)}
        elif block["type"] != "h3":  # a heading is a title
            block = {**block, "text": text(block["text"], before.get("text"))}
        out.append(block)
    return out


def value(name, ours, theirs, removed):
    """`ours` with its tokens; `theirs` is PD2R's value of the same field."""
    if isinstance(ours, str):
        return text(ours, theirs)
    if isinstance(ours, dict):
        return record(ours, theirs or {}, removed)
    theirs = theirs or []
    if name in ("values", "row"):  # one value a level, or a column
        return [text(x, theirs[i] if i < len(theirs) else None) for i, x in enumerate(ours)]
    if name == "variants":
        return variants(ours, theirs, removed)
    if name == "blocks" and any("type" in x for x in ours):  # written and table pages; item cards have no "type"
        return blocks(ours, theirs, removed)
    if ours + theirs and all(isinstance(x, dict) and "text" not in x for x in ours + theirs):
        return things(ours, theirs, removed)
    return lines(ours, theirs, removed)


def record(ours, theirs, removed):
    """A dict, field by field; fields only marks use are left alone."""
    out = dict(ours)
    facts = {}
    for name, mine in ours.items():
        if name in SAME or name.startswith(("released", "pd2r")):
            continue
        old = theirs.get(name)
        if name == "rows" and mine and isinstance(mine[0], list):
            out[name] = table(mine, old or [], ours.get("head", []), theirs.get("head", []), removed)
        elif name == "lines" and mine and isinstance(mine[0], (int, str)) and "covers" in ours:
            continue  # a recipe's row numbers in cubemain
        elif name in FACTS or not isinstance(mine, (str, list, dict)):
            if mine != old:
                facts[name] = old
        else:
            out[name] = value(name, mine, old, removed)
    if facts:
        out["pd2r_facts"] = facts
    if "values" in ours and out["values"] != ours["values"]:
        out["pd2r_changed"] = True
    return out


def entries(built):
    """{(topic, page, the entry's "key" or name, which of that name): (entries list, index)}"""
    found = {}
    for topic in built["topics"]:
        if topic.get("kind") == "prose":  # pages written for pd2rX alone: PD2R has nothing to compare them with
            continue
        for page in topic["pages"]:
            seen = {}
            for i, entry in enumerate(page["entries"]):
                name = entry.get("key") or entry["name"]
                seen[name] = seen.get(name, 0) + 1
                found[topic["id"], page["id"], name, seen[name]] = (page["entries"], i)
    return found


def compare(built, theirs):
    """Note on every entry of `built` what differs from `theirs`, the content file of PD2R's tables."""
    old = entries(theirs)
    for where, (mine, i) in entries(built).items():
        if where not in old:
            mine[i] = {**mine[i], "pd2r_new": True}
            continue
        others, j = old[where]
        removed = []
        mine[i] = record(mine[i], others[j], removed)
        if removed:
            mine[i]["pd2r_removed"] = removed
        if mine[i].get("alt_skin") and not others[j].get("alt_skin"):
            for note in mine[i]["imported"]["notes"]:
                if "lternate skin" in note["text"]:
                    note["text"] += NEW
    return built


def mark_items(entry):
    """The "new" mark after each item's name in a written section: a list item's bold lead, a table row's first cell."""
    for block in entry["blocks"]:
        if block["type"] == "ul":
            block["items"] = [re.sub(r"^(\*\*[^*]+\*\*)", lambda m: m[1] + NEW, item) for item in block["items"]]
        for row in block.get("rows", ())[1:]:
            row[0] += NEW


def apply(built, root, checkout=None):
    """`checkout` is the one `built` was built with."""
    if MARKS and (Path(root) / REGISTER).is_file():  # a tree without the register names no PD2R commit
        compare(built, reference(root, checkout))
        for topic in built["topics"]:  # a written page says itself which of its sections pd2rX added
            for page in topic["pages"]:
                for entry in page["entries"]:
                    if entry.get("ours"):
                        mark_items(entry)
    return built
