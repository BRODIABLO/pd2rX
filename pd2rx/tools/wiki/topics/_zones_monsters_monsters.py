"""The Monsters and Pinnacle Bosses pages (BRODIABLO/Diablo#2076).

The text is the PD2 wiki's Monsters page with our corrections. Its tables of numbers are built here from
monstats.txt, monprop.txt, superuniques.txt, monlvl.txt and skills.txt instead of being copied.
"""

import html
import re

import item_database as db

from .. import markup, source
from . import _zones_monsters_maps as maps

PAGE = "Monsters"
PINNACLE = "Pinnacle Bosses"
# The entries of each page, in the wiki's order: (wiki heading, level).
ENTRIES = (("Regular Monsters", 2), ("Prime Evils", 2), ("Special Monsters", 2), ("Andariel", 3), ("Duriel", 3),
           ("Mephisto", 3), ("Key Holders", 3), ("Ubers", 2), ("Uber Tristram Prime Evils", 3), ("Uber Ancients", 3))
BOSSES = ((PINNACLE, 2), ("Diablo-Clone", 3), ("Rathma and Mendeln", 3), ("Lucion", 3))
PARENTS = ("Special Monsters", "Ubers", PINNACLE)  # "==="-level sections are entries of their own
RES_HEAD = ["Monster", "Phys", "Magic", "Fire", "Light", "Cold", "Pois"]
AURA_LEVELS = range(1, 14)  # one per 7 monster levels
# wiki label: monstats Id
UBERS = (("Uber Andariel (Lilith)", "uberandariel"), ("Uber Duriel", "uberduriel"), ("Uber Izual", "uberizual"),
         ("Uber Mephisto", "ubermephisto"), ("Uber Diablo", "uberdiablo"), ("Uber Baal", "uberbaal"),
         ("Diablo-Clone", "uberdiablonew"), ("Rathma", "rathmaBone"), ("Mendeln", "rathmaPoison"),
         ("Lucion", "Lucion"))
CLONE = (("Diablo-Clone", "uberdiablonew"), ("Bone Warriors", "dcloneskele"),
         ("Skeleton Archers", "dcloneskelearcher"), ("Skeleton Mages (fire)", "dcloneskmage_fire"),
         ("Skeleton Mages (lightning)", "dcloneskmage_ltng"), ("Skeleton Mages (cold)", "dcloneskmage_cold"),
         ("Skeleton Mages (poison)", "dcloneskmage_pois"))
RATHMA = (("Rathma", "rathmaBone"), ("Mendeln", "rathmaPoison"), ("Void Knights", "voidKnightCold"),
          ("Conjured Souls", "rathmaTotem"), ("Sanguine Bearers", "rathmaBloodGolem"))
LUCION = (("Lucion", "Lucion"), ("Shivering Children", "LucionSpawn"),
          ("Smouldering Defilers", "LucionSpawnRanged"), ("Anguished Mothers", "LucionSpawnTank"),
          ("Veiled Portals", "LucionSpawner"))
# (monstats Id, or a super unique's name): the Key Holders, in the wiki's order.
HOLDERS = (("The Countess", "The Countess"), ("Blood Raven", "bloodraven"), ("The Summoner", "summoner"),
           ("Bloodwitch the Wild", "Bloodwitch the Wild"), ("Nihlathak", "nihlathakboss"), ("Izual", "izual"))
ENCHANTED = {"9": ("ResFi(H)", 75)}  # monumod.txt Fire Enchanted, which the Countess always has


def rows_by(context, table, key):
    return {row[key]: row for row in context.gen.tables.table(table)}


def kind_of(row):
    return "Demon" if row["demon"] == "1" else "Undead" if "1" in (row["lUndead"], row["hUndead"]) else "-"


def number(row, key):
    return str(db.number(row[key]))


def resists(row, extra=None):
    return [str(db.number(row[key]) + (extra or {}).get(key, 0)) for key in maps.RESISTANCES]


def monster_stats(context, row):
    """(poison length reduction, curse reduction) the monster's Hell row of monprop.txt gives it."""
    props = rows_by(context, "monprop", "Id").get(row["MonProp"], {})
    found = {props[key]: db.number(props[key.replace("prop", "min")])
             for key in props if key.startswith("prop") and key.endswith("(H)") and props[key]}
    return str(found.get("res-pois-len", 0)), str(found.get("curse-res", 0))


def stat_tables(context, monsters, defense=False):
    """Two narrow tables for the wiki's one wide one: resistances, then level and the rest."""
    stats = rows_by(context, "monstats", "Id")
    first = [[*RES_HEAD, "PLR"]]
    second = [["Monster", "Level", "Type", "Curse red.", "Drain", "Block"]]
    if defense:
        second = [["Monster", "Level", "Type", "Drain", "Block", "Base HP", "Crit", "Def."]]
    for label, ident in monsters:
        row = stats[ident]
        length, curse = monster_stats(context, row)
        first.append([label, *resists(row), length])
        if defense:
            second.append([label, number(row, "Level(H)"), kind_of(row), number(row, "Drain(H)"),
                           number(row, "ToBlock(H)") + "%", "-".join(dict.fromkeys((number(row, "MinHP(H)"), number(row, "MaxHP(H)")))),
                           number(row, "Crit") + "%",
                           number(row, "AC(H)")])
        else:
            second.append([label, number(row, "Level(H)"), kind_of(row), curse, number(row, "Drain(H)"),
                           number(row, "ToBlock(H)")])
    return [{"type": "grid", "rows": first}, {"type": "grid", "rows": second}]


def holder_table(context):
    stats, uniques = rows_by(context, "monstats", "Id"), rows_by(context, "superuniques", "Superunique")
    found = [[*RES_HEAD, "Type", "Drain"]]
    for label, ident in HOLDERS:
        unique = uniques.get(ident)
        row = stats[unique["Class"] if unique else ident]
        extra = dict(ENCHANTED[unique[f"Mod{i}"]] for i in (1, 2, 3) if unique and unique[f"Mod{i}"] in ENCHANTED)
        found.append([label, *resists(row, extra), kind_of(row), number(row, "Drain(H)")])
    return [{"type": "grid", "rows": found}]


def health(context, ident):
    """A boss's Hell life: monstats.txt's percentages of the Hell life monlvl.txt gives its level."""
    row = rows_by(context, "monstats", "Id")[ident]
    level = rows_by(context, "monlvl", "Level")[row["Level(H)"]]
    low, high = (db.number(level["L-HP(H)"]) * db.number(row[key]) // 100 for key in ("MinHP(H)", "MaxHP(H)"))
    return f"{low:,}" if low == high else f"{low:,} - {high:,}"


def per_level(row, level):
    """EMin with its per-level steps: one value for skill levels 2-8, another for 9-16."""
    return (db.number(row["EMin"]) + sum(db.number(row["EMinLev1"]) for n in range(2, level + 1) if n <= 8)
            + sum(db.number(row["EMinLev2"]) for n in range(9, level + 1)))


def linear(row, first, level):
    return db.number(row[f"Param{first}"]) + (level - 1) * db.number(row[f"Param{first + 1}"])


def diminishing(row, first, level):
    low, high = (db.number(row[f"Param{n}"]) for n in (first, first + 1))
    return low + (high - low) * (110 * level // (level + 6)) // 100


def aura_tables(context):
    skills = rows_by(context, "skills", "skill")
    might, conc, fana, conv, vigor = (skills[f"Mon {name}"] for name in
                                      ("Might", "Concentration", "Fanaticism", "Conviction", "Vigor"))
    head = ["Aura", *(str(n) for n in AURA_LEVELS)]

    def line(label, value):
        return [label, *(str(value(n)) for n in AURA_LEVELS)]

    rows = [head, line("Monster level", lambda n: 7 * n),
            line("Might: damage %", lambda n: per_level(might, n)),
            line("Concentration: damage %", lambda n: linear(conc, 3, n)),
            line("Fanaticism: party damage %", lambda n: linear(fana, 5, n) // 2),
            line("Fanaticism: monster damage %", lambda n: linear(fana, 5, n)),
            line("Fanaticism: attack speed %", lambda n: diminishing(fana, 3, n)),
            line("Conviction: enemy resists %", lambda n: -linear(conv, 3, n)),
            line("Conviction: enemy defense %", lambda n: -diminishing(conv, 5, n)),
            line("Vigor: movement speed %", lambda n: diminishing(vigor, 5, n))]
    # turned on its side: one line per skill level fits both a phone and the game
    short = ["Lvl", "Mon lvl", "Might", "Conc", "Fan pty", "Fan mon", "Fan IAS", "Conv res",
             "Conv def", "Vigor"]
    turned = [list(column) for column in zip(*rows)]
    return [{"type": "grid", "rows": [short, *turned[1:]]}]


def curse_table(context):
    skills = rows_by(context, "skills", "skill")
    amplify, weaken, decrepify, lower = (skills[name] for name in (
        "MonAmplifyDamage", "MonWeaken", "MonDecrepify", "MonLowerRes"))
    speed = abs(db.number(decrepify["Param5"]))
    return [{"type": "table", "rows": [
        ["Curse", "Effect on the cursed target"],
        ["Amplify Damage", f"-{abs(db.number(amplify['Param5']))} percentage points of physical resistance."],
        ["Weaken", f"-{abs(db.number(weaken['Param5']))}% enhanced physical damage."],
        ["Decrepify", f"-{speed}% movement speed, attack rate, faster cast rate and leap speed; "
                      f"-{speed // 3} percentage points of physical resistance."],
        ["Lower Resist", f"-{abs(linear(lower, 5, 1))} percentage points of fire, lightning, cold and poison "
                         "resistance."]]}]


# {(entry, which wiki table of it): what replaces it}
BUILT = {("Regular Monsters", 0): aura_tables, ("Regular Monsters", 1): curse_table,
         ("Key Holders", 0): holder_table,
         ("Ubers", 0): lambda c: stat_tables(c, UBERS, defense=True),
         ("Diablo-Clone", 1): lambda c: stat_tables(c, CLONE),
         ("Rathma and Mendeln", 1): lambda c: stat_tables(c, RATHMA),
         ("Lucion", 1): lambda c: stat_tables(c, LUCION)}
# Life numbers written into the wiki's lines: {token a correction puts there: monstats Id}
HEALTH = {"{bloodraven}": "bloodraven", "{summoner}": "summoner", "{nihlathak}": "nihlathakboss"}
HEADING = re.compile(r"(?:={3,}\s*(.*?)\s*={3,}|'''((?:(?!''').)+)'''|<h4[^>]*>(.*?)</h[34]>)$")


# a table whose first column is its head: "! Entry" over "| value"
SIDE_HEAD = re.compile(r"\{\|[^\n]*\n![^\n!]*\n\|(?!-)")
SIDE_NAMES = ["Topic", "Details"]


def wiki_table(text, lines=False):
    """The wiki's table as a block; `lines` keeps each line of a cell on its own line."""
    [rows] = maps.wiki_tables(text)
    rows = [[html.unescape(maps.cell(c, lines)) for c in row] for row in rows]
    if SIDE_HEAD.match(text):
        rows.insert(0, SIDE_NAMES)
    width = max(map(len, rows))
    block = {"type": "table", "rows": [row + [""] * (width - len(row)) for row in rows]}
    return {**block, "lines": True} if lines else block


def blocks(context, name, body):
    """A section's headings, text and tables in order, with the built tables in the wiki's places."""
    for token, ident in HEALTH.items():
        if token in body:
            body = body.replace(token, health(context, ident))
    body = re.sub(r"<noinclude>.*?</noinclude>|<!--.*?-->", "", body, flags=re.S)
    found, run, tables = [], [], 0

    def flush():
        found.extend(maps.text_blocks("\n".join(run)))
        run.clear()

    for part in re.split(r"(^\{\|.*?^\|\}[^\n]*$)", body, flags=re.M | re.S):
        if part.startswith("{|"):
            flush()
            built = BUILT.get((name, tables))
            found += built(context) if built else [wiki_table(part, lines=name == PINNACLE)]
            tables += 1
            continue
        for line in part.split("\n"):
            if head := HEADING.match(line.strip()):
                flush()
                found.append({"type": "h3", "text": markup.plain(next(filter(None, head.groups()))).rstrip(":")})
            else:
                run.append(line)
        flush()
    return found


def sections(text):
    """{entry name: wiki body}. A parent's body ends where its first subsection's entry starts."""
    found = {}
    for title, body in source.sections(re.sub(r"<!--.*?-->", "", text, flags=re.S), 2).items():
        name = markup.plain(title)
        if name == "Ubers":
            # "Pinnacle Bosses" is a "===" section of Ubers
            body, mark, rest = body.partition(f"=== {PINNACLE} ===")
            found[PINNACLE] = rest if mark else ""
        head = body.partition("\n===")[0] + "\n" if name in PARENTS else body
        found[name] = head
        if name in PARENTS:
            found.update({markup.plain(k): v for k, v in source.sections(body, 3).items()})
    if PINNACLE in found:
        rest = found[PINNACLE]
        found[PINNACLE] = rest.partition("\n=== ")[0] + "\n"
        found.update({markup.plain(k): v for k, v in source.sections(rest, 3).items()})
    return found


def pages(context):
    """The two pages; none without the wiki's text, since all of it is imported."""
    text = context.page(PAGE)
    if text is None:
        return []
    bodies = sections(text)
    found = []
    for identity, wanted in ((PAGE, ENTRIES), (PINNACLE, BOSSES)):
        entries = []
        for name, level in wanted:
            body = context.corrected(identity, name, bodies[name])
            entries.append({"name": name, "title": name, "level": level, "blocks": blocks(context, name, body),
                            "corrections": context.corrections(identity, name)})
        found.append({"id": identity, "title": identity, "label": identity, "wiki_page": PAGE, "entries": entries})
    return found
