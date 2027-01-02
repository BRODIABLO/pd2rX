"""Skill Overview: the major differences from the original game, on the wiki's "Skill Changes" page (BRODIABLO/Diablo#2071).

The page is a written one, `pd2rx/wiki/pages/caster-skills/Skill_Changes.md`, in the form the pd2rX pages have: it holds
the statements of the PD2 wiki's "Skill Overview" that are proven, some with our values.
"""

from pathlib import Path

from .. import source
from . import pd2rx_features as prose

ORDER = 229.5  # place among the topics
PAGE, TITLE = "Skill Changes", "Skill Overview"
FILE = Path(__file__).resolve().parents[3] / "wiki" / "pages" / "caster-skills" / "Skill_Changes.md"


def build(context):
    pages = []
    if FILE.is_file():  # a tree without the file (the builder's own test repositories copy only the tools) has no page
        title, entries = prose.parse(FILE.read_text(encoding="utf-8"))
        for entry in entries:
            entry.update(links={}, corrections=[], front=False)
        known = {} if context.checkout is None else source.origins(context.checkout, context.pin)
        # the builder wants a wiki page for every page, as the pd2rX pages do
        wiki_page = PAGE if PAGE in known else "Main Page"
        pages.append({"id": PAGE, "title": title, "label": TITLE, "wiki_page": wiki_page, "entries": entries})
    return {"id": "skill-changes", "title": TITLE, "kind": "prose", "pages": pages}
