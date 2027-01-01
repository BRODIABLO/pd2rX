"""The site's left menu: the PD2 wiki's own menu page, without the pages we leave out and with our additions."""

import json
from pathlib import Path

LEFT_OUT = ("Guilds", "Low Level Dueling", "PvP Changes", "Support FAQ", "Bugs")  # and every ladder page
NOT_GROUPS = ("SEARCH", "TOOLBOX", "LANGUAGES")
OURS = "pd2rX"  # our own group, the third in the menu
ALIASES = {"Item Filtering": "Loot Filter"}  # menu entry -> the page it opens while it has none of its own
ADDITIONS = Path(__file__).resolve().parents[2] / "wiki" / "menu"  # one file per page group


def additions(folder=ADDITIONS):
    """[{group, target, label, before?}] of every `*.json` file in `folder`, in name order."""
    found, owner = [], {}  # owner: target -> the file that adds it
    for path in sorted(Path(folder).glob("*.json"), key=lambda path: path.name):
        for entry in json.loads(path.read_text(encoding="utf-8")):
            if entry["target"] in owner:
                raise SystemExit(f"wiki menu: {owner[entry['target']]} and {path.name} both add {entry['target']}")
            owner[entry["target"]] = path.name
            found.append(entry)
    return found


def build(text, added=()):
    """[{title, entries: [{target, label, source}]}] from the text of MediaWiki:Sidebar and our `added` entries."""
    groups = []
    for line in text.split("\n"):
        if line.startswith("** ") and groups:
            target, _, label = (part.strip().replace("_", " ") for part in line[3:].partition("|"))
            if target not in LEFT_OUT and "ladder" not in f"{target} {label}".lower():
                groups[-1]["entries"].append({"target": target, "label": label or target, "source": "wiki"})
        elif line.startswith("* "):
            groups.append({"title": line[2:].strip(), "entries": []})
    groups = [group for group in groups if group["title"] not in NOT_GROUPS]
    groups.insert(2, {"title": OURS, "entries": []})
    by_title = {group["title"]: group["entries"] for group in groups}
    for entry in added:
        if entry["group"] not in by_title:
            raise SystemExit(f"wiki menu: no group named {entry['group']!r} for {entry['target']}")
        entries = by_title[entry["group"]]
        targets = [known["target"] for known in entries]
        at = targets.index(entry["before"]) if entry.get("before") in targets else len(targets)
        entries.insert(at, {"target": entry["target"], "label": entry["label"], "source": "pd2rx"})
    return groups
