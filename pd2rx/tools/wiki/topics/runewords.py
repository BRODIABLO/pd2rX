"""All runeword pages: the runeword's own properties plus what each rune adds in that item."""

import re

import item_database as db

from .. import markup, source

# (our page id and the wiki page's title, item class, itemtypes code, gems.txt column prefix), in menu order.
PAGES = (("RWHelms", "Helm Runewords", "helm", "helmMod"), ("RWChests", "Chest Runewords", "tors", "helmMod"),
         ("RWShields", "Shield Runewords", "shld", "shieldMod"), ("RWQuivers", "Quiver Runewords", "misl", "helmMod"),
         ("RWWeapons", "Weapon Runewords", "weap", "weaponMod"))
QUIVERS = ("misl", "bowq", "xboq", "mboq", "mxbq")
RESISTS = ["res-fire", "res-cold", "res-ltng", "res-pois"]
ATTRIBUTES = ["str", "dex", "vit", "enr"]
# Codes that add the same stat under another name, and codes that stand for several.
SAME = {"swing1": "swing2", "swing3": "swing2", "cast1": "cast2", "cast3": "cast2", "balance1": "balance2",
        "balance3": "balance2", "block1": "block2", "block3": "block2", "move1": "move2", "move3": "move2"}
SPLIT = {"res-all": RESISTS, "all-stats": ATTRIBUTES, "str-and-vit": ["str", "vit"],
         "silence-fhr-ias": ["swing2", "balance2"], "plague-fcr-pierce": ["cast2", "pierce-pois"],
         "dmg-elem": ["dmg-fire", "dmg-ltng", "dmg-cold"]}
NEVER_SUM = {"indestruct", "noheal", "ignore-ac", "half-freeze", "nofreeze", "rip", "knock", "explosivearrow"}


def merged(properties, prefix, own, runes, gems):
    """The runeword's lines in one item class, summed the way the game's tooltip sums them."""
    found = []  # [code, param, min, max, may be summed]

    def add(code, param, low, high):
        code = code.lower()
        high = high if high != "" else low
        for part in SPLIT.get(code, [SAME.get(code, code)]):
            function = properties.gen.props.get(part, {}).get("func1")
            fixed = part in NEVER_SUM or part == "dmg-pois" or function == "17" \
                or (function in ("11", "19", "22") and part not in ("skill", "oskill"))
            text = "" if code == "dmg-elem" else param
            entry = next((e for e in found if not fixed and e[4] and e[:2] == [part, text]), None)
            if entry:
                entry[2] = str(db.number(entry[2]) + db.number(low))
                entry[3] = str(db.number(entry[3]) + db.number(high))
            else:
                found.append([part, text, low, high, not fixed])

    for cells in own:
        add(*cells)
    for rune in runes:
        for i in (1, 2, 3):
            if gems[rune][f"{prefix}{i}Code"]:
                add(*[gems[rune][f"{prefix}{i}{part}"] for part in ("Code", "Param", "Min", "Max")])
    for group, whole in ((RESISTS, "res-all"), (ATTRIBUTES, "all-stats")):
        parts = [e for e in found if e[0] in group]
        if [e[0] for e in parts].count(group[0]) == 1 and {e[0] for e in parts} == set(group) \
                and len({(db.number(e[2]), db.number(e[3])) for e in parts}) == 1:
            parts[0][0] = whole
            found = [e for e in found if e not in parts[1:]]
    physical = next((e for e in found if e[0] == "dmg-norm"), None)
    if physical:
        for code, index in (("dmg-min", 2), ("dmg-max", 3)):
            for entry in [e for e in found if e[0] == code]:
                physical[index] = str(db.number(physical[index]) + db.number(entry[2]))
                found.remove(entry)
    return [line for e in found
            if not (properties.gen.props.get(e[0], {}).get("func1") in ("1", "3", "8")
                    and db.number(e[2]) == db.number(e[3]) == 0)
            for line in properties.lines(*e[:4])]


def records(context):
    """{page id: [entry]} from runes.txt and gems.txt."""
    gen = context.gen
    gems = {r["code"]: r for r in gen.tables.table("gems")}
    pages = {page: {} for page, *_ in PAGES}
    for row in gen.tables.table("runes"):
        if row["complete"] != "1" or row["disallowCraftingInNonLadder"] == "1":
            continue
        name = gen.tr(row["Name"], row["*Rune Name"] or row["Name"])
        codes = db.values(*[row[f"Rune{i}"] for i in range(1, 7)])
        own = [[row[f"T1{part}{i}"] for part in ("Code", "Param", "Min", "Max")]
               for i in range(1, 8) if row[f"T1Code{i}"]]
        allowed = db.values(*[row[f"itype{i}"] for i in range(1, 7)])
        for page, _, kind, prefix in PAGES:
            types = [c for c in allowed if page_of(gen, c) == kind]
            if not types:
                continue
            lines = merged(context.properties, prefix, own, codes, gems)
            entry = pages[page].setdefault(name, {
                "name": name, "sockets": len(codes),
                "runes": [re.sub(r"\s+Rune(?:\s*\(#\d+\))?$", "", gen.base_name(gen.bases[c]), flags=re.I)
                          for c in codes],
                "required_level": max(db.number(gen.bases[c]["levelreq"]) for c in codes), "variants": []})
            same = next((v for v in entry["variants"] if [x["text"] for x in v["lines"]] == lines), None)
            names = [gen.type_name(c) for c in types]
            if same:
                same["types"] += [n for n in names if n not in same["types"]]
            else:
                entry["variants"].append({
                    "types": names,
                    "excluded": [gen.type_name(c) for c in db.values(*[row[f"etype{i}"] for i in (1, 2, 3)])],
                    "lines": [{"text": line, "source": "pd2rx"} for line in lines]})
    return {page: sorted(entries.values(), key=lambda e: (e["required_level"], e["name"]))
            for page, entries in pages.items()}


def page_of(gen, code):
    """The page a runes.txt item type belongs to, by its itemtypes ancestors."""
    if code == "pala":
        return "shld"
    kinds = gen.ancestors([code])
    if kinds & set(QUIVERS):
        return "misl"
    return next((kind for kind in ("weap", "helm", "tors", "shld") if kind in kinds), "misl")


def wiki_rows(body):
    """[(before, after)] from the section's comparison tables."""
    rows = []
    for table in re.findall(r"\{\|(?! class=\"non-table).*?\n\|\}", body, re.S):
        for row in re.split(r"\n\|-", table)[1:]:
            for line in row.split("\n"):
                if line.startswith("|") and not line.startswith(("|}", "|+")) and "||" in line:
                    before, after = line[1:].split("||", 1)
                    rows.append((markup.plain(before), markup.plain(after)))
    return rows


def paired(lines, rows):
    """The wiki's rows side by side with our lines. A wiki value no table line says is "not checked"."""
    free = list(range(len(lines)))
    out = []
    for before, after in rows:
        wanted = markup.key(before if after == "Removed" else after)
        index = next((i for i in free if markup.key(lines[i]) == wanted), None)
        if index is not None:
            free.remove(index)
            out.append({"before": before, "line": index})
        elif after == "Removed":
            out.append({"before": before, "removed": True})
        else:
            out.append({"before": before, "wiki": after, "checked": False})
    return out + [{"before": "", "line": i} for i in free]


def imported(context, page, entry, body):
    body = context.corrected(page, entry["name"], body)
    rows = wiki_rows(body)
    for variant in entry["variants"]:
        lines = [x["text"] for x in variant["lines"]]
        variant["compared"] = paired(lines, rows)
        for row in variant["compared"]:
            where = f"{page} / {entry['name']} ({', '.join(variant['types'])})"
            if "wiki" in row:
                context.report["differences"].append(f"{where}: only the wiki says {row['wiki']}")
        for before, after in rows:
            index = next((i for i, line in enumerate(lines) if markup.key(line) == markup.key(after)), None)
            if index is not None and markup.numbers(lines[index]) != markup.numbers(after):
                context.report["differences"].append(f"{where}: wiki {after}, pd2rX {lines[index]}")
    level = re.search(r"Required Level:(?:</b>)?\s*(\d+)", body)
    if level and int(level[1]) != entry["required_level"]:
        context.report["differences"].append(
            f"{page} / {entry['name']}: wiki level {level[1]}, pd2rX {entry['required_level']}")
    notes = []
    for line in re.sub(r"\{\|.*?\n\|\}", "", body, flags=re.S).split("\n"):
        text = markup.plain(line)
        if len(text) > 12 and not re.search(r"<p>|</?div|^[{|!]", line.strip()):
            notes.append(re.sub(r"^(Note:|[*:]+)\s*", "", text))
    return {"notes": notes, "changelog": markup.changelog(body)}


def build(context):
    found = records(context)
    pages = []
    for page, title, *_ in PAGES:
        text = context.page(page)
        bodies = {} if text is None else {markup.plain(k): v for k, v in source.sections(text, 3).items()}
        order = list(bodies)
        for entry in found[page]:
            entry["corrections"] = context.corrections(page, entry["name"])
            if entry["name"] in bodies:
                entry["imported"] = {"order": order.index(entry["name"]),
                                     **imported(context, page, entry, bodies[entry["name"]])}
        if text is not None:
            names = {e["name"] for e in found[page]}
            context.report["differences"] += [f"{page} / {n}: on the wiki, not in pd2rX's tables"
                                              for n in order if n not in names]
        pages.append({"id": page, "title": title, "wiki_page": page, "entries": found[page]})
    return {"id": "runewords", "title": "Runewords", "pages": pages}
