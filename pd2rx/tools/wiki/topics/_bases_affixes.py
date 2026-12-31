"""Shared by this group's topics."""

import item_database as db

from .. import source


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
