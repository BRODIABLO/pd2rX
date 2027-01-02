"""The players' words for what pd2rX changes outside the tables, from the register (BRODIABLO/Diablo#2221).

A file of `pd2rx/customizations/` says what a player sees of its change:

    [[wiki]]
    page = "RWHelms"      # content page id
    section = "Bulwark"   # an entry's name; "" is the page's lead
    mark = "changed"      # or "new"
    text = "..."          # short player words
    pd2r = "..."          # PD2R's behavior, only and always with "changed"

or, when no page has to say anything, only `skip = "why"`. `apply` notes each text in the "rules" of its entry or page.
"""

import tomllib
from pathlib import Path

from . import pd2r

FOLDER = "pd2rx/customizations"
KEYS = {"new": {"page", "section", "mark", "text"}, "changed": {"page", "section", "mark", "text", "pd2r"}}


def wrong(table):
    """What is wrong with one `[[wiki]]` table, or None."""
    if "skip" in table:
        return None if set(table) == {"skip"} and str(table["skip"]).strip() else "a skip is a reason and nothing else"
    keys = KEYS.get(table.get("mark"))
    if keys is None:
        return 'mark is "new" or "changed"'
    if set(table) != keys or not all(isinstance(table[k], str) and (table[k].strip() or k == "section") for k in keys):
        return f'a "{table["mark"]}" table has exactly {", ".join(sorted(keys))}'
    if any("—" in table[k] or "}}" in table[k] for k in keys):
        return 'game text takes a plain hyphen "-", and no "}}"'
    return None


def place(built, root):
    """Note the register's texts on `built`. (complaints, texts of pages not built yet)"""
    pages = {page["id"]: page for topic in built["topics"] for page in topic["pages"]}
    complaints, unbuilt = [], []
    for path in sorted(Path(root, FOLDER).glob("*.toml")):
        for table in tomllib.loads(path.read_text(encoding="utf-8")).get("wiki", []):
            fault = wrong(table)
            if fault:
                complaints.append(f"{path.name}: [[wiki]]: {fault}")
                continue
            if "skip" in table:
                continue
            page, section = pages.get(table["page"]), table["section"]
            if page is None:
                unbuilt.append(f"{path.name}: {table['page']} / {section}")
                continue
            found = [e for e in page["entries"] if e["name"] == section] if section else [page]
            if not found:
                complaints.append(f"{path.name}: {table['page']} has no section {section!r}")
                continue
            said = table["text"] + (pd2r.NEW if table["mark"] == "new" else pd2r.was(table["pd2r"]))
            for item in found:
                item.setdefault("rules", []).append(said)
    return complaints, unbuilt


def apply(built, root):
    """`place` for the build: a wrong table or section stops it. Returns the texts of pages not built yet."""
    complaints, unbuilt = place(built, root)
    if complaints:
        raise SystemExit("wiki rules: " + "; ".join(complaints))
    return unbuilt


def problems(repo, built, changed):
    """What the pull request check fails on: a changed register file without `[[wiki]]`, and `place`'s complaints.

    `changed` are the changed paths, relative to `repo`; `built` is a content file of the head, which gets the texts.
    """
    found = []
    for path in changed:
        file = Path(repo, path)
        if path.startswith(FOLDER + "/") and path.endswith(".toml") and file.is_file():
            if "wiki" not in tomllib.loads(file.read_text(encoding="utf-8")):
                found.append(f"{path} says nothing for the wiki: add a [[wiki]] table with the players' words, or "
                             'one with only skip = "why" (pd2rx/docs/wiki.md, "A page group adds marks")')
    return found + place(built, repo)[0]
