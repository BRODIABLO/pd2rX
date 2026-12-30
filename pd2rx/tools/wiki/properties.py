"""Table properties as the sentences the wiki pages show; extends item_database's generator, never re-reads."""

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


def num(value):
    return f"{value:.4f}".rstrip("0").rstrip(".")


def roll(lo, hi):
    return num(lo) if lo == hi else f"[{num(min(lo, hi))}-{num(max(lo, hi))}]"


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

    def _stat(self, stat, lo, hi):
        row = self.gen.item_stats.get(stat, {})
        text = self.gen.tr(row.get("descstrpos", ""), "")
        if not text:
            self.unknown.add(stat)
            return f"{stat}: {roll(lo, hi)}"
        if "%d" in text or "%+d" in text:
            return fill(text, lo, hi)
        func = row.get("descfunc")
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
            return [(f"+{a}" if a == b else f"Adds {a}-{b}") + f" Poison Damage over {num(frames // 25)} Seconds"]
        row = self.gen.props.get(code)
        if not row:
            self.unknown.add(code)
            return [f"{code}: {value}"]
        return [self._function(row[f"func{i}"], row[f"stat{i}"], row[f"val{i}"], param, lo, hi)
                for i in range(1, 8) if row[f"func{i}"]]

    def _function(self, func, stat, val, param, lo, hi):
        text = self.gen.tr(self.gen.item_stats.get(stat, {}).get("descstrpos", ""), "")
        name, owner = self._skill(param) if param and func in ("11", "19", "22") else ("", "")
        if func == "11":  # chance to cast: min is the chance, max the skill level
            line = re.sub("%d", num(hi), re.sub("%d", num(lo), text, count=1), count=1)
            return line.replace("%%", "%").replace("%s", name)
        if func == "19":
            return f"Level {num(hi)} {name} ({num(lo)} Charges)"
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
        if func == "24":
            monster = self._table("monstats")[int(param)]
            return f"{roll(lo, hi)}% Reanimate as: {self.gen.tr(monster['NameStr'])}"
        if func == "17":
            if stat == "item_replenish_durability":
                return f"Repairs 1 Durability in {num(100 / db.number(param))} Seconds"
            if stat == "item_replenish_charges":
                return f"Replenish 1 Charge in {num(round(100 / db.number(param), 1))} Seconds"
            if param:
                lo = hi = db.number(param)
            scale = 2 ** db.number(self.gen.item_stats[stat]["op param"])
            lo, hi = lo / scale, hi / scale
            total = f"[{int(lo)}-{int(hi * 99)}]"
            line = re.sub(r"%\+?d", lambda m: ("+" if "+" in m[0] else "") + total, text)
            unit = "%" if "%%" in text else ""
            return line.replace("%%", "%") + f" (+{roll(lo, hi)}{unit} per Character Level)"
        return self._stat(stat, lo, hi)
