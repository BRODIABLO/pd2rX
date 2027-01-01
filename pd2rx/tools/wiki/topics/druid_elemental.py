"""Druid Elemental Skills: per-level numbers from skills.txt, synergies from the skill's tooltip lines."""

import re

import item_database as db

from .. import markup, source
from ..properties import num

ORDER = 200  # place among the topics
PAGE = "Elemental Skills"
ALL_PAGE = {"id": "All Druid Skills", "title": "All Druid Skills", "wiki_page": "All Druid Skills",
            "sections": [PAGE, "Shape Shifting Skills", "Summoning Skills"]}
ICONS = "files/data/hd/global/ui/spells/druid/drskillicon.sprite"
SKILL_PAGE_OF = "Hurricane"  # skills on the same tab of the Druid's tree as this one
SYNERGY_LINE = "76"
TEXT_LINE = "18"  # in the synergy block: a bonus in words, from no skill
# "<skill>: <number> <words>", by line type: a percentage, a plain number, or a decimal as `calca.calcb`
WORDED_LINES = {"63": "+{}%", "67": "+{}", "42": "+{}"}
UNITS = {"StrIncRadiusplev": " yd"}  # the game's words name no unit
PER_USE = {"Arctic Blast": 25, "Firestorm": 75}  # tables hold these per frame; the wiki shows them per second
# a table headed so counts the levels of a Skeletal Mage's missile, not of the skill
MISSILE_LEVELS = "missile"
MISSILE_HEAD = "Necromage Missile Level"
BOUNDS = ((2, 8), (9, 16), (17, 22), (23, 28), (29, 999))
PER_FRAME = re.compile(r"\s*See below for unrounded per-frame data:$")  # tables we do not import
FRACTIONAL = ("Mana Cost", "Cooldown (seconds)")


def scaled(row, base, prefix, level):
    value = db.number(row[base])
    for i, (first, last) in enumerate(BOUNDS, 1):
        value += db.number(row[f"{prefix}{i}"]) * max(0, min(level, last) - first + 1)
    return value * 2 ** (db.number(row["HitShift"]) - 8)


def level_rows(name, row):
    """{label: values for levels 1..60}; only what the skill's table row defines."""
    def each(function):
        return [function(level) for level in range(1, 61)]

    def param(i, level):
        return db.number(row[f"Param{i}"]) + db.number(row[f"Param{i + 1}"]) * (level - 1)

    rows = {}
    if db.number(row["EMax"]) and name == "Cyclone Armor":
        rows["Elemental Damage Absorbed"] = each(lambda n: scaled(row, "EMax", "EMaxLev", n))
    elif db.number(row["EMax"]):
        element = {"fire": "Burning" if name == "Firestorm" else "Fire", "cold": "Cold"}.get(row["EType"], row["EType"])
        times = PER_USE.get(name, 1)
        rows[f"{element} Damage (min)"] = each(lambda n: scaled(row, "EMin", "EMinLev", n) * times)
        rows[f"{element} Damage (max)"] = each(lambda n: scaled(row, "EMax", "EMaxLev", n) * times)
    if db.number(row["MaxDam"]):
        rows["Physical Damage (min)"] = each(lambda n: scaled(row, "MinDam", "MinLevDam", n))
        rows["Physical Damage (max)"] = each(lambda n: scaled(row, "MaxDam", "MaxLevDam", n))
    if db.number(row["mana"]):
        frames = 25 if name == "Arctic Blast" else 1
        rows["Mana Cost"] = each(lambda n: max(
            db.number(row["minmana"]),
            (db.number(row["mana"]) + db.number(row["lvlmana"]) * (n - 1)) * 2 ** (db.number(row["manashift"]) - 8))
            * frames)
    if name in ("Hurricane", "Armageddon"):
        rows["Duration (seconds)"] = each(lambda n: param(1, n) / 25)
    if name == "Twister":
        rows["Number of Twisters"] = each(lambda n: min(int(param(3, n) / 2), db.number(row["Param5"])))
    if name == "Gust":
        rows["Cooldown (seconds)"] = each(lambda n: max(163 - n * 5, 13) / 25)
    return {label: [num(round(v + 1e-9, 3)) if label in FRACTIONAL else num(int(v + 1e-9)) for v in values]
            for label, values in rows.items()}


def effect(template, value):
    """The game's synergy line, such as "%s: %+d%% Cold Damage per Level", without the skill's name."""
    if "%+d" not in template:
        raise SystemExit(f"synergy line without a number: {template!r}")
    return template.replace("%s: ", "").replace("%+d", f"+{value}").replace("%%", "%")


def constant(row, formula):
    """A synergy line's number: a literal, or one of the skill's parameters."""
    param = re.fullmatch(r"par(\d)", formula.strip())
    return row[f"Param{param[1]}"] if param else formula.strip()


def words_line(context, row, desc, i):
    kind, words = desc[f"dsc3line{i}"], desc[f"dsc3textb{i}"]
    value = constant(row, desc[f"dsc3calca{i}"])
    if kind == "42":
        tenths = constant(row, desc.get(f"dsc3calcb{i}") or "0")
        value = value if tenths in ("", "0") else f"{value}.{tenths}"
    effect = f"{WORDED_LINES[kind].format(value)}{UNITS.get(words, '')} {context.gen.tr(words).strip()}"
    return {"skill": context.gen.tr(desc[f"dsc3texta{i}"]), "value": value, "effect": effect, "source": "pd2rx"}


def synergies(context, row, desc):
    found = []
    for i in range(1, 8):
        if desc.get(f"dsc3line{i}") in WORDED_LINES:
            found.append(words_line(context, row, desc, i))
        elif desc.get(f"dsc3line{i}") == SYNERGY_LINE:
            value = constant(row, desc[f"dsc3calca{i}"])
            found.append({"skill": context.gen.tr(desc[f"dsc3textb{i}"]),
                          "value": value,
                          "effect": effect(context.gen.tr(desc[f"dsc3texta{i}"], ""), value), "source": "pd2rx"})
        elif desc.get(f"dsc3line{i}") == TEXT_LINE:
            found.append({"skill": "", "value": "", "effect": context.gen.tr(desc[f"dsc3texta{i}"]), "source": "pd2rx"})
    return found


def same_bonus(synergies, skill, said):
    """(our numbers for it, whether one of them is the wiki's) for a wiki synergy "<skill>: <said>"; a skill may give a bonus and
    widen the radius."""
    radius = "radius" in said.lower()
    ours = [s["value"] for s in synergies if s["skill"] == skill and ("radius" in s["effect"].lower()) == radius]
    number = re.search(r"[+-](\d+(?:\.\d+)?)", said)
    return ours, bool(number) and any(abs(db.number(v) - db.number(number[1])) < 0.1 for v in ours)


def described(text):
    """The game's description on one line; what grows "per level" is a sentence of its own."""
    return " ".join(re.sub(r"\s*\n\s*(?=[^\n]*per level$)", ". ", text.strip()).split())


def records(context):
    gen = context.gen
    skills = gen.tables.table("skills")
    descs = {r["skilldesc"]: r for r in gen.tables.table("skilldesc") if r["skilldesc"]}
    druid = [(gen.skills[r["*Id"]][0], r, descs[r["skilldesc"]]) for r in skills
             if r["charclass"] == "dru" and r["*Id"] and r["skilldesc"] in descs]
    tab = next(desc["SkillPage"] for name, _, desc in druid if name == SKILL_PAGE_OF)
    entries = []
    for name, row, desc in sorted((s for s in druid if s[2]["SkillPage"] == tab),
                                  key=lambda s: (db.number(s[1]["reqlevel"]), int(s[1]["*Id"]))):
        entries.append({
            "name": name, "skill_id": int(row["*Id"]), "icon_frame": db.number(desc["IconCel"]),
            "description": described(gen.tr(desc["str long"], "")),
            "required_level": db.number(row["reqlevel"]), "source": "pd2rx",
            "rows": [{"label": k, "values": v, "source": "pd2rx"} for k, v in level_rows(name, row).items()],
            "synergies": synergies(context, row, desc)})
    return entries


def table_head(table):
    """What a wiki table counts by, then its columns: `["Hard Level", "0", "1", ...]`."""
    cells = [markup.plain(re.sub(r'^.*\|', "", cell)).strip()
             for line in re.findall(r'^! *(scope="col"[^\n]*)', table, re.M) for cell in line.split("!!")]
    first = next((i for i, cell in enumerate(cells) if cell[:1].isdigit()), len(cells))
    return [cells[first - 1] if first else "Level", *cells[first:]]


def headed_tables(body):
    """[(head, label, values)] of the tables that count something; per-frame tables are skipped."""
    return [(table_head(table), markup.plain(found[1]), [markup.plain(x) for x in found[2].split("||")])
            for table in re.findall(r"\{\|.*?\n\|\}", body.split('{| class="non-table')[0], re.S)
            if "Per-Frame" not in table
            for found in re.finditer(r'scope="row" *\| *([^\n]+)\n\|([^\n]+)', table)]


def wiki_tables(body):
    """[(start level, label, values)] of `headed_tables`; a table by missile level starts at MISSILE_LEVELS."""
    starts = {"Hard Level": 0, MISSILE_HEAD: MISSILE_LEVELS}
    return [(starts.get(head[0], 1), label, values) for head, label, values in headed_tables(body)]


def differing_level(label, wiki, ours):
    """The first level at which the wiki's value is not ours, past rounding; None when there is none."""
    limit = 0.11 if label in FRACTIONAL else 1
    return next((level for level, (a, b) in enumerate(zip(wiki, ours), 1)
                 if abs(db.number(a) - db.number(b)) > limit), None)


def imported(context, entry, body, page=PAGE):
    """The wiki's facts, notes and changelog; values our rows do not hold say whether they are checked."""
    name = entry["name"]
    body = context.corrected(page, name, body)
    ours = {r["label"]: r for r in entry["rows"]}
    result = {"facts": [], "rows": [], "synergies": [], "notes": [], "changelog": markup.changelog(body)}
    for start, label, values in wiki_tables(body):
        row = ours.get(label) if start == 1 else None
        if row is None:
            result["rows"].append({"label": label, "start": start, "values": values,
                                   **context.value_marks(page, name, label, f"{label} {' '.join(values)}")})
        elif differing_level(label, values, row["values"]):
            level = differing_level(label, values, row["values"])
            result["rows"].append({"label": label, "start": start, "values": values, "replaced_by_pd2rx": True})
            context.report["differences"].append(
                f"{page} / {name}: {label} at level {level}: wiki {values[level - 1]}, "
                f"pd2rX {row['values'][level - 1]}")
    in_synergies = False
    main = re.sub(r"\{\|.*?\n\|\}", "", body, flags=re.S)
    worded = {s["effect"] for s in entry["synergies"] if not s["skill"]}
    for line in main.split("\n"):
        raw, text = line.strip(), markup.plain(line).lstrip("*: ")
        if not text or raw.startswith(("{", "|", "!")):
            continue
        fact = re.match(r"(Description|Required Level|Required Skills):\s*(.*)", text) \
            or (raw.startswith("*") and re.match(r"\*\s*'''.*?'''\s*:", raw) and re.match(r"([^:]+):\s*(.*)", text))
        if re.search(r"(receives|benefits from|gets) bonuses from", text, re.I):
            in_synergies = True
        elif fact:
            in_synergies = False
            label, value = fact[1].strip(), fact[2].strip()
            known = {"Required Level": str(entry["required_level"]),
                     "Mana Cost": ours.get("Mana Cost", {}).get("values", [None])[0]}.get(label)
            if label == "Description" or known == value:
                continue
            if known is not None:
                context.report["differences"].append(f"{page} / {name}: {label} wiki {value}, pd2rX {known}")
            else:
                result["facts"].append({"label": label, "value": value,
                                        **context.value_marks(page, name, label, f"{label}: {value}")})
        elif in_synergies and raw.startswith("*"):
            if re.sub(r" \([^()]*\)$", "", text) in worded:  # the wiki adds a remark in parentheses
                continue
            skill, _, rest = text.partition(":")
            known, exact = same_bonus(entry["synergies"], skill, rest)
            if not known:
                result["synergies"].append({"text": text, **context.value_marks(page, name, text, text)})
            if not exact:
                context.report["differences"].append(
                    f"{page} / {name}: wiki synergy {text}, pd2rX {', '.join(known) or 'none'}")
        else:
            in_synergies = False
            result["notes"] += context.notes(page, name, [PER_FRAME.sub("", text)])
    return result


def build(context):
    entries = records(context)
    text = context.page(PAGE)
    bodies = {} if text is None else {markup.plain(k): v for k, v in source.sections(text, 2).items()}
    order = list(bodies)
    for entry in entries:
        entry["corrections"] = context.corrections(PAGE, entry["name"])
        if entry["name"] in bodies:
            entry["imported"] = {"order": order.index(entry["name"]),
                                 **imported(context, entry, bodies[entry["name"]])}
    if text is not None:
        names = {e["name"] for e in entries}
        context.report["differences"] += [f"{PAGE} / {n}: on the wiki, not in pd2rX's tables"
                                          for n in order if n not in names]
    return {"id": "druid-elemental", "title": "Druid - Elemental Skills", "kind": "skills",
            "icons": {"sprite": ICONS, "frames": 62}, "all_page": ALL_PAGE,
            "pages": [{"id": PAGE, "title": PAGE, "label": PAGE, "wiki_page": PAGE, "entries": entries}]}
