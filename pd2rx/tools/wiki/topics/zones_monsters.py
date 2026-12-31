"""The Zones page (BRODIABLO/Diablo#2076): one table per act from levels.txt. levels.txt leaves Act empty for Act 1."""

import item_database as db

ORDER = 600
TABLE = "files/data/global/excel/levels.txt"
LAST_ZONE = 136  # later levels.txt rows are maps and event arenas
HEAD = ["Zone", "Normal", "Nightmare", "Hell", "Waypoint", "Density (Hell)"]


def acts(context):
    """[entry] of every zone with a level, by act."""
    found = {}
    if (context.gen.tables.root / TABLE).exists():
        for row in context.gen.tables.table("levels"):
            if not row["Name"] or not 0 < db.number(row["Id"]) <= LAST_ZONE or not db.number(row["MonLvlEx(H)"]):
                continue
            found.setdefault(db.number(row["Act"]) + 1, []).append(
                [context.gen.tr(row["LevelName"], row["Name"]),
                 *(str(db.number(row[key])) for key in ("MonLvlEx", "MonLvlEx(N)", "MonLvlEx(H)")),
                 "" if row["Waypoint"] in ("", "255") else "yes", str(db.number(row["MonDen(H)"]) or "")])
    return [{"name": f"Act {act}", "head": HEAD, "rows": rows, "corrections": context.corrections("Zones", f"Act {act}")}
            for act, rows in sorted(found.items())]


def build(context):
    entries = acts(context)
    pages = [{"id": "Zones", "title": "Zones", "label": "Zones", "wiki_page": "Zones", "entries": entries}] if entries else []
    every = {"id": "All World Pages", "title": "All World Pages", "wiki_page": "Zones" if entries else "Main Page",
             "sections": ["Zones", "Maps", "Monsters", "Mercenaries"]}
    return {"id": "zones-monsters", "title": "World", "kind": "zones_monsters", "all_page": every, "pages": pages}
