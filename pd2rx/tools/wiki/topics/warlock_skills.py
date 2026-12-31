"""Warlock skills, one page per tree: table numbers, the tooltip's synergy lines and our own explanations.

The PD2 wiki has no Warlock, so nothing is imported: the explanations are the group's corrections file.
"""

import re

import item_database as db

from ..properties import num
from . import _warlock_skills
from .druid_elemental import described

ORDER = 230  # place among the topics
ICONS = "files/data/hd/global/ui/spells/warlock/waskillicon.sprite"
TREES = {1: "Demon Skills", 2: "Eldritch Skills", 3: "Chaos Skills"}  # skilldesc SkillPage
# The wiki has no Warlock page; the site credits the page every build reads.
SOURCE = "Main Page"
ALL_PAGE = {"id": "All Warlock Skills", "title": "All Warlock Skills", "wiki_page": SOURCE,
            "sections": list(TREES.values())}
# The tooltip says "damage from attacks"; the shield takes physical damage only (docs/research/warlock/mechanics.md G4).
CORRECTED = {"Psychic Ward": ("damage from attacks", "physical damage")}
SYNERGY_LINES = ("76", "79")  # a percentage or a number; a value over a divisor


def value(text, row, all_rows, divisor=""):
    """A synergy line's number: `12`, `par8`, `pa10/100`, `skill('Blood Oath'.pa11)`, over `divisor` when given."""
    top, _, over = text.strip("() ").partition("/")
    if top.isdigit() and not (over or divisor):
        return top
    found = re.fullmatch(r"(?:skill\('(.+?)'\.)?pa?r?(\d+)\)?", top)
    if not found:
        raise SystemExit(f"wiki: cannot read the synergy value {text!r}")
    of = all_rows[found[1]] if found[1] else row
    result = db.number(of[f"Param{found[2]}"]) / db.number(over or divisor or "1")
    return num(round(result, 2))


def synergies(context, row, desc, all_rows):
    found = []
    for i in range(1, 8):
        if desc.get(f"dsc3line{i}") not in SYNERGY_LINES:
            continue
        template = context.gen.tr(desc[f"dsc3texta{i}"], "")
        number = value(desc[f"dsc3calca{i}"], row, all_rows,
                       desc[f"dsc3calcb{i}"] if desc[f"dsc3line{i}"] == "79" else "")
        effect = template.replace("%s: ", "").replace("%+d", f"+{number}").replace("%d", number).replace("%%", "%")
        found.append({"skill": context.gen.tr(desc[f"dsc3textb{i}"]), "value": number, "effect": effect,
                      "source": "pd2rx"})
    return found


def records(context):
    """[(tree number, entry)] of every Warlock skill, in the order of their required levels."""
    skills = context.gen.tables.table("skills")
    all_rows = {r["skill"]: r for r in skills}
    descs = {r["skilldesc"]: r for r in context.gen.tables.table("skilldesc") if r["skilldesc"]}
    mine = sorted((r for r in skills if r.get("charclass") == "war" and r["*Id"] and r.get("skilldesc") in descs),
                  key=lambda r: (db.number(r["reqlevel"]), int(r["*Id"])))
    names = {r["skill"]: context.gen.skills[r["*Id"]][0] for r in mine}
    out = []
    for row in mine:
        desc = descs[row["skilldesc"]]
        tree = db.number(desc["SkillPage"])
        requires = [names[row[c]] for c in ("reqskill1", "reqskill2", "reqskill3") if row.get(c)]
        description = described(context.gen.tr(desc["str long"], ""))
        if row["skill"] in CORRECTED:
            description = description.replace(*CORRECTED[row["skill"]])
        out.append((tree, {
            "name": names[row["skill"]], "skill_id": int(row["*Id"]), "icon_frame": db.number(desc["IconCel"]),
            "description": description,
            "required_level": db.number(row["reqlevel"]), "requires": requires, "source": "pd2rx",
            "rows": [{"label": k, "values": v, "source": "pd2rx"}
                     for k, v in _warlock_skills.rows(all_rows, row["skill"]).items()],
            "synergies": synergies(context, row, desc, all_rows),
            "corrections": context.corrections(TREES[tree], names[row["skill"]])}))
    return out


def build(context):
    # A cut-down tree, such as a test's, lacks the icons or a table: no Warlock page there.
    try:
        found = records(context) if (context.gen.tables.root / ICONS).is_file() else []
    except FileNotFoundError:
        found = []
    pages = [{"id": title, "title": title, "label": title, "wiki_page": SOURCE,
              "entries": [entry for tree, entry in found if tree == number]}
             for number, title in TREES.items()]
    pages = [page for page in pages if page["entries"]]
    return {"id": "warlock-skills", "title": "Warlock Skills", "kind": "warlock_skills",
            **({"icons": {"sprite": ICONS, "frames": 62}} if pages else {}), "all_page": ALL_PAGE, "pages": pages}
