"""Table properties as the sentences the wiki pages show; extends item_database's generator, never re-reads."""

import csv
import re

import item_database as db

CLASSES = list(db.CLASS_NAMES.values())
# Codes whose player text no single stat string carries; {v} is the roll.
FIXED = {
    "dmg%": "+{v}% Enhanced Damage", "dmg-min": "+{v} to Minimum Damage", "dmg-max": "+{v} to Maximum Damage",
    "indestruct": "Indestructible", "res-all": "All Resistances +{v}", "all-stats": "+{v} to all Attributes",
    "fireskill": "+{v} to Fire Skills", "noheal": "Prevent Monster Heal",
    "explosivearrow": "Fires Explosive Arrows or Bolts (Level {v})",
}
ADDED = {"dmg-norm": "", "dmg-fire": "Fire ", "dmg-ltng": "Lightning ", "dmg-cold": "Cold ", "dmg-mag": "Magic ",
         "dmg-elem": "Fire/Lightning/Cold "}
MAP_LENGTHS = {"map_mon_coldlength": "Chill", "map_mon_poisonlength": "Poison"}


def counted(row):
    """What a skill row's table counts by, then its columns: the row's own `head`, else levels from its `start`."""
    start = row.get("start", 1)
    return tuple(row.get("head") or ("Level" if start else "Hard Level",
                                     *(str(start + i) for i in range(len(row["values"])))))


def num(value):
    return f"{value:.4f}".rstrip("0").rstrip(".")


def roll(lo, hi):
    return num(lo) if lo == hi else f"[{num(min(lo, hi))}-{num(max(lo, hi))}]"


def seconds(lo, hi):
    return f"{roll(lo, hi)} Second" + ("" if lo == hi == 1 else "s")


def signed(lo, hi):
    """A roll that carries its own sign when the whole of it is negative."""
    return "-" + roll(-hi, -lo) if lo < 0 and hi < 0 else roll(lo, hi)


def fill(template, lo, hi):
    """A game string with its %d / %+d / %s places set to the roll; a negative roll carries its own sign."""
    negative = lo < 0 and hi < 0
    value = roll(abs(lo), abs(hi)) if negative else roll(lo, hi)
    if negative:
        template = template.replace("-%d", "%d")
    template = re.sub(r"%\+d", lambda m: ("-" if negative else "+") + value, template)
    return re.sub(r"%[dsi]", lambda m: ("-" if negative else "") + value, template).replace("%%", "%")


class Properties:
    def __init__(self, gen):
        self.gen = gen
        self.unknown = set()
        self.left_off = set()  # property groups a page shows no line for
        self._cache = {}

    def _table(self, name):
        if name not in self._cache:
            self._cache[name] = self.gen.tables.table(name)
        return self._cache[name]

    def _skill(self, param):
        """(shown name, class name) of the skill a property names by id or table name."""
        rows = self._table("skills")
        row = next((r for r in rows if param and (r["*Id"] == param or r["skill"].lower() == param.lower())), None)
        if not row:
            return param, ""
        return self.gen.skills.get(row["*Id"], (param,))[0], db.CLASS_NAMES.get(row["charclass"], "")

    def _group(self, code):
        """The row of a property group. The game's own table holds them: pd2rX ships none, so the copy in
        `pd2rx/wiki/` stands in until it does."""
        if "propertygroups" not in self._cache:
            root = self.gen.tables.root
            paths = (root / db.DATA / "global/excel/propertygroups.txt", root / "pd2rx/wiki/propertygroups.txt")
            path = next((path for path in paths if path.is_file()), None)
            text = path.read_text(encoding="utf-8-sig").splitlines() if path else []
            self._cache["propertygroups"] = {row["code"].lower(): row for row in
                                             csv.DictReader(text, delimiter="\t", quoting=csv.QUOTE_NONE)}
        return self._cache["propertygroups"].get(code)

    def _choices(self, group):
        """A group's lines under PickMode 0, which gives every property. Modes 1 and 2 pick at random (the game's
        data guide), and neither it nor the tables say how many: such a group is left off and listed. A numeric
        parameter range (a random skill tab) is one choice per parameter."""
        choices = []
        for i in range(1, 9):
            code, first, last = group[f"Prop{i}"], group[f"ParMin{i}"], group[f"ParMax{i}"]
            if not code:
                continue
            ranged = first.isdigit() and last.isdigit() and first != last
            for param in map(str, range(int(first), int(last) + 1)) if ranged else [first]:
                choices.append(self.lines(code, param, group[f"ModMin{i}"] or "0", group[f"ModMax{i}"]))
        if group["PickMode"] == "0" or len(choices) == 1:
            return [line for choice in choices for line in choice]
        self.left_off.add(group["code"].lower())
        return []

    def _charged(self, param, low, high):
        """"Level X Skill (Y Charges)". Below 0, `low` gives -low plus level x -low / 8 charges and `high` raises the
        skill level with the item level, from the skill's required level up to 99; 0 is the game's own default."""
        rows = self._table("skills")
        row = next((r for r in rows if param and (r["*Id"] == param or r["skill"].lower() == param.lower())), {})
        need = max(1, db.number(row.get("reqlevel", "")))

        def level(item):
            if high > 0:
                return high
            if high < 0:
                return max(1, (item - need) // (max(1, 99 - need) // -high))
            return max(1, min((item - need) // 4 + 1, db.number(row.get("maxlvl", "")) or 20))

        def charges(skill):
            return 5 if not low else low if low > 0 else max(1, min(255, skill * -low // 8 - low))

        levels = level(need), level(99)
        return f"Level {roll(*levels)} {self._skill(param)[0]} ({roll(*map(charges, levels))} Charges)"

    def _stat(self, stat, lo, hi):
        row = self.gen.item_stats.get(stat, {})
        text = self.gen.tr(row.get("descstrpos", ""), "")
        noun = self.gen.tr(row.get("descstr2", ""), "")
        func = row.get("descfunc")
        if text and noun and func in ("6", "7", "8", "9"):  # "<who> <value> <what>": the map stats
            if row.get("descval") == "0":
                return f"{text} {noun}"
            plus = "+" if func in ("6", "8") and not (lo < 0 and hi < 0) else ""
            unit = "%" if func in ("7", "8") else ""
            value = f"{plus}{signed(lo, hi)}{unit}"
            return f"{value} {text} {noun}" if row.get("descval") == "1" else f"{text} {value} {noun}"
        if not text:
            self.unknown.add(stat)
            return f"{stat}: {roll(lo, hi)}"
        if "%d" in text or "%+d" in text:
            return fill(text, lo, hi)
        if func == "19" or row.get("descval") == "0":
            return text
        sign = "-" if lo < 0 and hi < 0 else "+"
        value = roll(abs(lo), abs(hi))
        shown = {"1": sign + value, "2": value + "%", "3": value, "4": sign + value + "%", "12": sign + value}.get(func)
        if shown is None:
            self.unknown.add(f"{stat}/{func}")
            return f"{text} {roll(lo, hi)}"
        return f"{shown} {text}" if row.get("descval") == "1" else f"{text} {shown}"

    def lines(self, code, param, low, high):
        """The player lines of one property cell group (code, param, min, max)."""
        code = code.lower()
        lo = db.number(low)
        hi = db.number(high if high != "" else low)
        value = roll(lo, hi)
        if code == "es-efficiency-and-es-when-equip":
            return [f"Level {value} Energy Shield When Equipped"]
        if code in ("cold-len", "pois-len"):  # frames, 25 to the second
            what = "Chill" if code == "cold-len" else "Poison"
            return [f"{what} lasts {seconds(lo / 25, hi / 25)}"]
        if code == "sock":
            count = param or (value if hi else "")
            return ["Socketed" + (f" ({count})" if count else "")]
        if code == "ethereal":
            return [self.gen.tr("strethereal", "Ethereal (Cannot be Repaired)")]
        if code == "sorc-skill-rand-ctc":  # pd2rX's own function (plugin/core-rules/item_rules.cpp)
            delayed = int(lo * 0.67)
            level = roll(hi - 4, hi)  # less (required level - 6) / 6 of the skill picked, which is 1 to 30
            return [f"+{param} to a Random Sorceress Skill",
                    f"{num(lo)}% Chance to Cast that Skill at Level {level} on Casting"
                    f" ({delayed}% when it has a Casting Delay)"]
        if code in FIXED:
            return [FIXED[code].format(v=value)]
        if code == "freeze":
            return ["Freezes Target" + (f" +{value}" if hi > 1 else "")]
        if code in ADDED and lo == hi:
            return [f"+{num(lo)} {ADDED[code]}Damage"]
        if code in ADDED:
            return [f"Adds {num(lo)}-{num(hi)} {ADDED[code]}Damage"]
        if code == "dmg-pois":
            frames = db.number(param)
            a, b = round(lo * frames / 256), round(hi * frames / 256)
            return [(f"+{a}" if a == b else f"Adds {a}-{b}") + f" Poison Damage over {seconds(frames // 25, frames // 25)}"]
        row = self.gen.props.get(code)
        if not row and self._group(code):
            return self._choices(self._group(code))
        if not row:
            self.unknown.add(code)
            return [f"{code}: {value}"]
        parts = [i for i in range(1, 8) if row[f"func{i}"]]
        if len(parts) > 1:  # an element's own stat line says it; func 21 would name a class
            parts = [i for i in parts if (row[f"func{i}"], row[f"stat{i}"]) != ("21", "item_elemskill")]
        return [line for i in parts  # a game string can hold two lines
                for line in self._function(row[f"func{i}"], row[f"stat{i}"], row[f"val{i}"], param, lo, hi).split("\n")]

    def _function(self, func, stat, val, param, lo, hi):
        text = self.gen.tr(self.gen.item_stats.get(stat, {}).get("descstrpos", ""), "")
        name, owner = self._skill(param) if param and func in ("11", "19", "22") else ("", "")
        if func == "11" and "%d" in text:  # chance to cast: min is the chance, max the skill level
            line = re.sub("%d", num(hi), re.sub("%d", num(lo), text, count=1), count=1)
            return line.replace("%%", "%").replace("%s", name)
        if func == "19":
            return self._charged(param, lo, hi)
        if stat == "maxdurability":
            return f"{'+' if hi >= 0 else ''}{signed(lo, hi)} to Maximum Durability"
        if func == "22":
            if stat == "item_aura":
                return f"Level {roll(lo, hi)} {name} Aura When Equipped"
            if stat == "item_skillonequip":
                return f"Level {roll(lo, hi)} {name} When Equipped"
            only = f" ({owner} Only)" if owner and stat != "item_nonclassskill" else ""
            return f"+{roll(lo, hi)} to {name}{only}"
        if func == "21":
            return f"+{roll(lo, hi)} to {CLASSES[int(val)]} Skill Levels"
        if func == "10":
            tab = int(param)
            stats = [r for r in self._table("charstats") if r["class"] != "Expansion"][tab // 3]
            return f"{fill(self.gen.tr(stats[f'StrSkillTab{tab % 3 + 1}']), lo, hi)} ({CLASSES[tab // 3]} Only)"
        if stat == "item_reanimate":
            # by *hcIdx: the table's "Expansion" line shifts every row after monster 409
            monster = next(r for r in self._table("monstats") if r["*hcIdx"] == param)
            return f"{roll(lo, hi)}% Reanimate as: {self.gen.tr(monster['NameStr'])}"
        if func == "17":
            if param:
                lo = hi = db.number(param)
            if stat in MAP_LENGTHS:  # frames, with no string of their own
                return f"Monsters' {MAP_LENGTHS[stat]} lasts {seconds(lo / 25, hi / 25)}"
            if stat == "item_replenish_durability":
                return f"Repairs 1 Durability in {seconds(100 / hi, 100 / lo)}"
            if stat == "item_replenish_charges":
                return fill(text, lo, hi)  # the game's own line
            scale = 2 ** db.number(self.gen.item_stats[stat]["op param"])
            lo, hi = lo / scale, hi / scale
            total = f"[{int(lo)}-{int(hi * 99)}]"
            line = re.sub(r"%\+?d", lambda m: ("+" if "+" in m[0] else "") + total, text)
            unit = "%" if "%%" in text else ""
            return line.replace("%%", "%") + f" (+{roll(lo, hi)}{unit} per Character Level)"
        return self._stat(stat, lo, hi)
