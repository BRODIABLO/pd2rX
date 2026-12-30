"""The site's left menu: the PD2 wiki's own menu page, without the pages we leave out and with our additions."""

LEFT_OUT = ("Guilds", "Low Level Dueling", "PvP Changes", "Support FAQ", "Bugs")  # and every ladder page
NOT_GROUPS = ("SEARCH", "TOOLBOX", "LANGUAGES")
WARLOCK = {"target": "All Warlock Skills", "label": "Warlock", "source": "pd2rx"}
PD2RX = {"title": "pd2rX", "entries": [{"target": name, "label": name, "source": "pd2rx"}
                                       for name in ("What pd2rX Adds", "Differences from PD2")]}


def build(text):
    """[{title, entries: [{target, label, source}]}] from the text of MediaWiki:Sidebar."""
    groups = []
    for line in text.split("\n"):
        if line.startswith("** ") and groups:
            target, _, label = (part.strip().replace("_", " ") for part in line[3:].partition("|"))
            if target not in LEFT_OUT and "ladder" not in f"{target} {label}".lower():
                groups[-1]["entries"].append({"target": target, "label": label or target, "source": "wiki"})
        elif line.startswith("* "):
            groups.append({"title": line[2:].strip(), "entries": []})
    groups = [group for group in groups if group["title"] not in NOT_GROUPS]
    for group in groups:
        if group["title"] == "Skills":
            targets = [entry["target"] for entry in group["entries"]]
            at = targets.index("Mercenary Skills") if "Mercenary Skills" in targets else len(targets)
            group["entries"].insert(at, WARLOCK)
    return groups[:2] + [PD2RX] + groups[2:]
