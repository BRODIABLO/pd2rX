"""Generate the in-game item database JSON from pd2rX's own tables (BRODIABLO/Diablo#864).

The in-game database is Falendar's D2RR Item Database plugin (MIT, https://github.com/falendar85/d2rr-item-database).
It reads two catalogs embedded in its DLL: `database.json` (uniques, sets, runewords, bases) and `guides.json`
(Cube recipes). This module writes both from the committed tables in `files/data/`, so every entry matches what the
game loads. Nothing is taken from the Reimagined website or wiki, whose catalogs the plugin shipped with.

    python pd2rx/tools/item_database.py OUT_DIR           # writes database.json, guides.json, generation-report.json
    python pd2rx/tools/item_database.py OUT_DIR --check   # also fail when the output differs from OUT_DIR's files

Output is deterministic: the same tables always give the same bytes.
"""

import argparse
import csv
import functools
import hashlib
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA = Path("files/data")
SCHEMA_VERSION = 1
ORIGIN = "PD2R"
DASH = "\u2014"
CLASS_NAMES = {
    "ama": "Amazon", "sor": "Sorceress", "nec": "Necromancer", "pal": "Paladin",
    "bar": "Barbarian", "dru": "Druid", "ass": "Assassin", "war": "Warlock",
}
# Property codes whose stat text the tables do not carry as one simple template.
MANUAL_TEMPLATES = {"dmg%": "%+d%% Enhanced Damage", "res-all": "All Resistances %+d", "sock": "Socketed (%d)"}
ALIASES = {
    "ac": "defense", "ac%": "enhanced_defense", "dmg%": "enhanced_weapon_damage", "swing1": "ias", "swing2": "ias",
    "swing3": "ias", "cast1": "fcr", "cast2": "fcr", "cast3": "fcr", "balance1": "fhr", "move1": "frw",
    "allskills": "all_skills", "lifesteal": "life_leech", "manasteal": "mana_leech", "crush": "crushing_blow",
    "deadly": "deadly_strike", "openwounds": "open_wounds", "nofreeze": "cannot_be_frozen",
    "res-all": "all_resistances", "res-fire": "fire_resistance", "res-cold": "cold_resistance",
    "res-ltng": "lightning_resistance", "res-pois": "poison_resistance", "hp": "life", "mana": "mana",
    "str": "strength", "dex": "dexterity", "vit": "vitality", "enr": "energy", "mag": "magic_find",
    "gold": "gold_find", "sock": "sockets",
}
QUANTITY_RECIPE = re.compile(r"^(RUNE (?:UN)?STACK|RUNE (?:DOWN|UP)GRADE|ORB (?:UN)?STACK) - ", re.I)
COLOR_CODE = re.compile("ÿc.|[-]")
CLASS_CODES = {code: f"{name}" for code, name in CLASS_NAMES.items()}
SIMPLE_FUNCS = ("1", "2", "8")  # properties.txt functions that roll one stat directly from min and max
INT = re.compile(r"-?\d+")
# itemstatcost.txt descfunc values that print the value as a percentage; 4 and 8 also print a leading sign.
PERCENT_FUNCS = {"2": False, "7": False, "4": True, "8": True}
TEMPLATE_ARG = re.compile(r"%(?:\d|s|c)")
TEMPLATE_ARG_ANY = re.compile(r"%[s0-9]")


def number(value):
    """The table cell as a JSON number, an int when whole (as JavaScript's Number would print it)."""
    try:
        result = float(value)
    except (TypeError, ValueError):
        return 0
    if result != result:
        return 0
    return int(result) if result == int(result) else result


def span(lo, hi):
    return str(lo) if lo == hi else f"{lo}–{hi}"


def values(*entries):
    return [e for e in entries if e]


def distinct(entries):
    return list(dict.fromkeys(entries))


def group_by(rows, key):
    groups = {}
    for row in rows:
        groups.setdefault(key(row), []).append(row)
    return groups


class Row(dict):
    """A table row; a column the table lacks reads as an empty cell, as in the game's own table reader."""

    def __missing__(self, key):
        return ""


# One build reads the same table for many pages, and a test run builds many times: a content is parsed once.
@functools.lru_cache(maxsize=128)
def _rows(name, raw):
    reader = csv.reader(raw.decode("utf-8-sig").splitlines(), delimiter="\t", quoting=csv.QUOTE_NONE)
    headers = next(reader)
    rows = []
    for line, cells in enumerate(reader, start=2):
        row = Row((h, cells[i] if i < len(cells) else "") for i, h in enumerate(headers))
        row["file"], row["line"] = f"{name}.txt", line
        rows.append(row)
    return rows


@functools.lru_cache(maxsize=64)
def _texts(raw):
    return [(entry["Key"], entry["enUS"]) for entry in json.loads(raw.decode("utf-8-sig"))
            if entry.get("Key") and entry.get("enUS")]


class Tables:
    """The tables and strings under `<root>/files/data`, with each input's SHA-256."""

    def __init__(self, root):
        self.root = Path(root)
        self.hashes = {}
        self.strings = {}
        self._load_strings()

    def _read(self, relative):
        raw = (self.root / DATA / relative).read_bytes()
        self.hashes[relative.as_posix()] = hashlib.sha256(raw).hexdigest()
        return raw

    def table(self, name):
        relative = Path("global/excel") / f"{name}.txt"
        return [Row(row) for row in _rows(name, self._read(relative))]  # the caller's own: some add to them

    def _load_strings(self):
        folder = self.root / DATA / "local/lng/strings"
        for path in sorted(folder.glob("*.json")):
            if path.name == "chinese-overlay.json":
                continue
            self.strings.update(_texts(self._read(Path("local/lng/strings") / path.name)))


def clean(text):
    return COLOR_CODE.sub("", text).strip()


class Generator:
    def __init__(self, tables):
        self.tables = tables
        self.warnings = {}
        t = tables.table
        self.types = {r["Code"]: r for r in t("itemtypes") if r["Code"]}
        self.item_stats = {r["Stat"]: r for r in t("itemstatcost") if r["Stat"]}
        self.props = {r["code"]: r for r in t("properties") if r["code"]}
        self.auto = group_by([r for r in t("automagic") if r["spawnable"] == "1"], lambda r: r["group"])
        base_rows = [r for name in ("armor", "weapons", "misc") for r in t(name)]
        base_rows = [r for r in base_rows if r["code"] and r["name"]]
        self.bases = {r["code"]: r for r in base_rows}
        self.gear = [r for r in base_rows if r["spawnable"] == "1" and r["file"] != "misc.txt"]
        self.families = group_by(self.gear, lambda r: r["normcode"] or r["code"])
        desc = {r["skilldesc"]: r for r in t("skilldesc") if r["skilldesc"]}
        self.skills = {}
        for r in t("skills"):
            if r["*Id"]:
                key = desc.get(r["skilldesc"], {}).get("str name", "")
                self.skills[r["*Id"]] = (self.tr(key, r["skill"]), r["skill"])
        self.skill_names = {name: shown for shown, name in self.skills.values()}

    # -- text ---------------------------------------------------------------------------------------------------
    def tr(self, key, fallback=None):
        fallback = key if fallback is None else fallback
        return clean(self.tables.strings.get(key, fallback or ""))

    def base_name(self, row):
        return self.tr(row["namestr"], row["name"]).splitlines()[0] if self.tr(row["namestr"], row["name"]) else ""

    def type_name(self, code):
        return self.types[code]["ItemType"] if code in self.types and self.types[code]["ItemType"] else code

    def ancestors(self, codes):
        seen = set()

        def visit(code):
            if not code or code in seen:
                return
            seen.add(code)
            kind = self.types.get(code)
            if kind:
                visit(kind["Equiv1"])
                visit(kind["Equiv2"])

        for code in codes:
            visit(code)
        return seen

    # -- properties ---------------------------------------------------------------------------------------------
    def property(self, code, param, lo, hi, qualifier=""):
        if not code or code == "oskill_hide":
            return None
        definition = self.props.get(code, {})
        stat = self.item_stats.get(definition.get("stat1", ""), {})
        template = MANUAL_TEMPLATES.get(code) or self.tr(stat.get("descstrpos", ""), "")
        raw = {"code": code, "param": param, "min": lo, "max": hi}
        if param == "0":  # set and runeword bonus rows write 0 for "no parameter"
            param = ""
        variable = lo != "" and hi != "" and INT.fullmatch(lo) and INT.fullmatch(hi)
        simple = bool(
            variable and int(lo) <= int(hi) and not param
            and (code in MANUAL_TEMPLATES or (not definition.get("func2") and definition.get("func1") in SIMPLE_FUNCS))
            and not TEMPLATE_ARG.search(template)
        )
        amount = span(lo, hi)
        text = self.known_property(code, param, lo, hi, amount)
        if text:
            return {"property_id": ALIASES.get(code, code), "canonical_name": text, "min_value": None,
                    "max_value": None, "unit": "number", "text": text + (f" ({qualifier})" if qualifier else ""),
                    "conditional": bool(qualifier), "per_level": code.endswith("/lvl"), "scope": "", "raw": raw}
        label = template if (not definition.get("func2") and template and not TEMPLATE_ARG_ANY.search(template)) \
            else (definition.get("*Tooltip") or code)
        percent = stat.get("descfunc") in PERCENT_FUNCS and "%" not in template
        if simple and template:
            if percent:
                sign = "+" if PERCENT_FUNCS[stat["descfunc"]] and int(lo) >= 0 else ""
                value = f"{sign}{amount}%"  # the stat's descfunc adds the unit the localized text leaves out
                detail = f"{value} {template}" if stat.get("descval") == "1" else f"{template} {value}"
            elif "%" not in template and lo == hi == "1":
                detail = template  # an on/off stat such as Cannot Be Frozen
            elif "%" in template:
                def fill(match):
                    return f"+{amount}" if "+" in match.group(0) and int(lo) >= 0 else amount

                detail = re.sub(r"%\+?[dDi]", fill, template).replace("%%", "%")
            else:
                detail = f"{template} {amount}"
        else:
            parts = values(param and f"parameter {self.tr(param)}", (lo or hi) and f"roll {amount}")
            head = code if label == code else f"{code} ({label})"
            detail = head + (f" [{', '.join(parts)}]" if (param or lo or hi) else "")
            self.warnings[code] = self.warnings.get(code, 0) + 1
        return {
            "property_id": ALIASES.get(code, code), "canonical_name": label,
            "min_value": int(lo) if simple else None, "max_value": int(hi) if simple else None,
            "unit": "percent" if "%%" in template or percent else "number",
            "text": detail + (f" ({qualifier})" if qualifier else ""), "conditional": bool(qualifier),
            "per_level": code.endswith("/lvl"), "scope": "", "raw": raw,
        }

    def known_property(self, code, param, lo, hi, amount):
        """The player text of the few multi-operand properties whose operands the tables fix, else ''."""
        if code in CLASS_CODES and not param and INT.fullmatch(lo) and INT.fullmatch(hi):
            return f"+{amount} to {CLASS_CODES[code]} Skill Levels"
        if code == "ethereal":
            return "Ethereal (Cannot be Repaired)"
        if code in ("skill", "oskill") and lo != "" and INT.fullmatch(lo):
            skill = self.skills.get(param) if code == "skill" else None
            name = skill[0] if skill else self.skill_names.get(param) if code == "oskill" else None
            if name:
                return f"+{amount} to {name}"
        return ""

    def modifiers(self, row, prefixes, suffixes, qualifier=""):
        found = (self.property(*[row.get(p + str(s), "") for p in prefixes], qualifier) for s in suffixes)
        return [p for p in found if p]

    # -- bases --------------------------------------------------------------------------------------------------
    def base_fields(self, row):
        if not row:
            return {"base": [], "base_code": [], "type": [], "weapon_type": [], "category": ["Other"],
                    "class": [], "tier": ["Other"], "origin": [ORIGIN]}
        kind = self.types.get(row["type"])
        category = {"weapons.txt": "Weapon", "armor.txt": "Armor"}.get(row["file"], "Other")
        if category == "Other":
            tier = "Other"
        elif row["code"] == row["ultracode"] and row["code"] != row["normcode"]:
            tier = "Elite"
        elif row["code"] == row["ubercode"] and row["code"] != row["normcode"]:
            tier = "Exceptional"
        else:
            tier = "Normal"
        return {
            "base": [self.base_name(row)], "base_code": [row["code"]], "type": values(self.type_name(row["type"])),
            "weapon_type": values(self.type_name(row["type"])) if category == "Weapon" else [],
            "category": [category], "class": values(CLASS_NAMES.get(kind["Class"] if kind else "")),
            "tier": [tier], "origin": [ORIGIN],
        }

    def bonus_damage_label(self, row):
        kinds = self.ancestors(values(row["type"], row["type2"]))
        return "Smite Damage" if "shld" in kinds else "Kick Damage" if "boot" in kinds else "Bonus Damage"

    def base_details(self, row):
        if not row:
            return {}, []
        numbers = {"required_level": number(row["levelreq"]), "strength": number(row["reqstr"]),
                   "dexterity": number(row["reqdex"])}
        lines = [f"Required Level: {numbers['required_level']}"]
        for key, label in (("strength", "Required Strength"), ("dexterity", "Required Dexterity")):
            if numbers[key]:
                lines.append(f"{label}: {numbers[key]}")
        weapon = row["file"] == "weapons.txt"
        for key, label, lo, hi in (
            ("defense", "Defense", "minac", "maxac"),
            ("damage", "Damage" if weapon else self.bonus_damage_label(row), "mindam", "maxdam"),
            ("two_hand_damage", "Two-Hand Damage", "2handmindam", "2handmaxdam"),
            ("throw_damage", "Throw Damage", "minmisdam", "maxmisdam"),
        ):
            if not number(row[hi]):
                continue
            numbers[key] = (number(row[lo]) + number(row[hi])) / 2
            if numbers[key] == int(numbers[key]):
                numbers[key] = int(numbers[key])
            lines.append(f"{label}: {span(row[lo], row[hi])}")
        if weapon:
            lo, hi = ("mindam", "maxdam") if number(row["maxdam"]) else ("2handmindam", "2handmaxdam")
            numbers["min_damage"], numbers["max_damage"] = number(row[lo]), number(row[hi])
            numbers["avg_damage"] = (numbers["min_damage"] + numbers["max_damage"]) / 2
            numbers["weapon_speed"] = number(row["speed"])
            lines.append(f"Base weapon speed: {numbers['weapon_speed']}")
        if number(row["block"]):
            lines.append(f"Chance to Block: {row['block']}%")
        if number(row["durability"]) and row["nodurability"] != "1":
            lines.append(f"Durability: {row['durability']}")
        kind = self.types.get(row["type"])
        if number(row["gemsockets"]) and kind:
            caps = [min(number(row["gemsockets"]), number(kind[f"MaxSockets{i}"])) for i in (1, 2, 3)]
            numbers["sockets_low"], numbers["sockets_mid"], numbers["sockets_high"] = caps
            numbers["max_sockets"] = max(caps)
            lines.append(
                f"Base socket caps (through ilvl {kind['MaxSocketsLevelThreshold1']}, "
                f"through {kind['MaxSocketsLevelThreshold2']}, above): {' / '.join(str(c) for c in caps)}")
        return numbers, lines

    @staticmethod
    def record(tab, ident, name, fields, numbers, properties, lines, row, extra=None):
        out = {
            "id": f"{tab}:{ident}", "tab": tab, "name": name, "fields": fields, "numbers": numbers,
            "properties": properties, "display_lines": lines,
            "source_ref": {"file": row["file"], "row": row["line"], "index": str(ident), "code": row.get("code", "")},
            "search_text": "\n".join([name, *lines]),
        }
        out.update(extra or {})
        return out

    def base_records(self):
        records = []
        for row in self.gear:
            fields = self.base_fields(row)
            numbers, lines = self.base_details(row)
            family = row["normcode"] or row["code"]
            type_codes = self.ancestors(values(row["type"], row["type2"]))
            properties = []
            for affix in self.auto.get(row["auto prefix"], []):
                if any(affix[f"itype{i}"] in type_codes for i in range(1, 8)) \
                        and not any(affix[f"etype{i}"] in type_codes for i in range(1, 6)):
                    for i in (1, 2, 3):
                        p = self.property(*[affix.get(f"mod{i}{k}", "") for k in ("code", "param", "min", "max")],
                                          f"possible automagic: {affix['Name']}")
                        if p:
                            properties.append(p)
            name = self.base_name(row)
            fields.update({"name": [name], "set": [], "base_family_code": [family],
                           "base_family": [self.base_name(m) for m in self.families[family]]})
            records.append(self.record("bases", row["code"], name, fields, numbers, properties,
                                       [name, *lines, *[p["text"] for p in properties]], row))
        return records

    # -- uniques and sets ---------------------------------------------------------------------------------------
    def item_records(self):
        t = self.tables.table

        def enabled(row):
            return row["index"] and row["*ID"] != "" and row["disabled"] != "1" and row["spawnable"] == "1"

        set_items = [r for r in t("setitems") if enabled(r)]
        set_groups = group_by(set_items, lambda r: r["set"])
        sets = {r["index"]: r for r in t("sets") if r["index"]}
        records = []
        for tab, rows in (("uniques", [r for r in t("uniqueitems") if enabled(r)]), ("sets", set_items)):
            for row in rows:
                base = self.bases.get(row.get("code") or row.get("item"))
                fields = self.base_fields(base)
                numbers, base_lines = self.base_details(base)
                numbers["required_level"] = max(numbers.get("required_level", 0), number(row["lvl req"]))
                name = self.tr(row["index"]).splitlines()[0] if self.tr(row["index"]) else row["index"]
                set_name = self.tr(sets[row["set"]]["name"]) if row.get("set") in sets else self.tr(row.get("set", ""))
                properties = self.modifiers(row, ("prop", "par", "min", "max"), range(1, 13))
                socket = next((p for p in properties if p["raw"]["code"] == "sock"), None)
                if socket:
                    numbers["sockets"] = number(socket["raw"]["max"])
                if tab == "sets":
                    group = sets.get(row["set"], {})
                    for i in range(1, 6):
                        for p in self.modifiers(row, ("aprop", "apar", "amin", "amax"), (f"{i}a", f"{i}b"),
                                                f"{i + 1} set pieces"):
                            properties.append({**p, "text": f"Item set bonus: {p['text']}"})
                        if i >= 2:
                            for p in self.modifiers(group, ("PCode", "PParam", "PMin", "PMax"), (f"{i}a", f"{i}b"),
                                                    f"{i} set pieces"):
                                properties.append({**p, "text": f"Partial set bonus: {p['text']}"})
                    for p in self.modifiers(group, ("FCode", "FParam", "FMin", "FMax"), range(1, 9), "full set"):
                        properties.append({**p, "text": f"Full set bonus: {p['text']}"})
                lines = [name, *fields["base"], f"Required Level: {numbers['required_level']}",
                         *[s for s in base_lines if not s.startswith("Required Level:")],
                         *[p["text"] for p in properties]]
                if set_name:
                    lines += [f"Set: {set_name}", *[self.tr(m["index"]) for m in set_groups.get(row["set"], [])]]
                fields.update({"name": [name], "set": values(set_name)})
                records.append(self.record(tab, f"{row['*ID']}:{row['index']}", name, fields, numbers, properties,
                                           lines, row, None))
                records[-1]["source_ref"]["code"] = row.get("code") or row.get("item") or ""
        return records

    # -- runewords ----------------------------------------------------------------------------------------------
    def runeword_records(self):
        records = []
        for row in self.tables.table("runes"):
            if row["complete"] != "1" or row["disallowCraftingInNonLadder"] == "1":
                continue
            name = self.tr(row["Name"], row["*Rune Name"] or row["Name"])
            codes = values(*[row[f"Rune{i}"] for i in range(1, 7)])
            runes = [re.sub(r"\s+Rune(?:\s*\(#\d+\))?$", "", self.base_name(self.bases[c]), flags=re.I)
                     if c in self.bases else c for c in codes]
            allowed = values(*[row[f"itype{i}"] for i in range(1, 7)])
            forbidden = values(*[row[f"etype{i}"] for i in range(1, 4)])
            compatible = []
            for base in self.gear:
                kinds = self.ancestors(values(base["type"], base["type2"]))
                if any(c in kinds for c in allowed) and not any(c in kinds for c in forbidden) \
                        and self.base_details(base)[0].get("max_sockets", 0) >= len(runes):
                    compatible.append(base)
            properties = self.modifiers(row, ("T1Code", "T1Param", "T1Min", "T1Max"), range(1, 8))
            kinds = distinct([*[self.type_name(c) for c in allowed], *[self.type_name(b["type"]) for b in compatible]])
            lines = [name, f"Runes: {' + '.join(runes)}", f"Eligible types: {', '.join(self.type_name(c) for c in allowed)}",
                     *([f"Excluded types: {', '.join(self.type_name(c) for c in forbidden)}"] if forbidden else []),
                     *[p["text"] for p in properties]]
            fields = {"name": [name], "base": [], "base_code": [], "type": kinds, "weapon_type": [],
                      "category": ["Runeword"], "class": [], "tier": ["Other"], "origin": [ORIGIN], "set": [],
                      "runes": runes, "compatible_base": sorted(distinct([self.base_name(b) for b in compatible]))}
            numbers = {"required_level": max([0, *[number(self.bases[c]["levelreq"]) for c in codes if c in self.bases]]),
                       "sockets": len(runes), "rune_count": len(runes)}
            records.append(self.record("runewords", f"{row['Name']}:{','.join(allowed)}", name, fields, numbers,
                                       properties, lines, row))
        return records

    # -- Cube recipes -------------------------------------------------------------------------------------------
    def reagent(self, value):
        key, *flags = value.strip('"').split(",")
        row = self.bases.get(key)
        name = self.base_name(row) if row else self.tr(key, self.type_name(key))
        return name + (f" ({', '.join(flags)})" if flags else "")

    def guide_records(self):
        records, quantity = [], {}
        for row in self.tables.table("cubemain"):
            if row["enabled"] != "1" or not row["description"]:
                continue
            name = row["description"]
            match = QUANTITY_RECIPE.match(name)
            if match:
                quantity.setdefault(match.group(1), []).append(row)
                continue
            if re.match(r"ENCHANT ITEM", name, re.I):
                tab = "item-enchants"
            elif re.match(r"CRAFT ITEM", name, re.I):
                tab = "item-crafting"
            elif re.search(r"\borb of\b|^CORRUPT ITEM", name, re.I):
                tab = "orbs"
            else:
                tab = "cube-recipes"
            reagents = [self.reagent(row[f"input {i}"]) for i in range(1, 8) if row[f"input {i}"]]
            outputs = []
            for suffix, prefix in (("", ""), (" b", "b "), (" c", "c ")):
                result = row[f"output{suffix}"]
                if not result:
                    continue
                mods = []
                for i in range(1, 6):
                    key = f"{prefix}mod {i}"
                    if not row[key]:
                        continue
                    p = self.property(row[key], row[f"{key} param"], row[f"{key} min"], row[f"{key} max"])
                    if p:
                        chance = row[f"{key} chance"]
                        mods.append(f"{chance}%: {p['text']}" if chance else p["text"])
                outputs.append("\n".join([self.reagent(result), *mods]))
            difficulty = {0: "Normal", 1: "Nightmare", 2: "Hell"}.get(int(number(row["min diff"])), row["min diff"])
            conditions = values(
                row["min diff"] and f"Minimum difficulty: {difficulty}",
                row["class"] and f"Class: {row['class']}",
                row["op"] and f"Cube condition: op {row['op']}, parameter {row['param'] or '—'}, "
                              f"value {row['value'] or '—'}",
                row["firstLadderSeason"] and f"First ladder season: {row['firstLadderSeason']}",
                row["lastLadderSeason"] and f"Last ladder season: {row['lastLadderSeason']}")
            record = self.record(tab, f"cubemain:{row['line']}", name, {"source": [row["file"]]}, {"order": row["line"]},
                                 [], conditions or ["Horadric Cube recipe"], row,
                                 {"guide_tables": [{"title": "", "headers": ["Reagents", "=", "Outcome"],
                                                    "rows": [["\n".join(reagents), "=", "\n\n".join(outputs)]]}]})
            record["search_text"] += "\n" + "\n".join([*reagents, *outputs])
            records.append(record)
        for mechanic, rows in quantity.items():
            names = distinct([self.reagent(re.sub(r",qty=\d+", "", v, flags=re.I))
                              for r in rows for v in (r["input 1"], r["input 2"], r["output"]) if v])
            title = mechanic.lower().capitalize()
            tab = "orbs" if mechanic.startswith("ORB") else "cube-recipes"
            records.append(self.record(
                tab, f"quantity:{mechanic}", title, {"source": [rows[0]["file"]]}, {"order": rows[0]["line"]}, [],
                [f"{len(rows)} enabled quantity-specific recipes", f"Items: {', '.join(names)}"], rows[0]))
        return records


def generate(root):
    """Return (database, guides, report) for the tables under `root`."""
    tables = Tables(root)
    gen = Generator(tables)
    records = gen.base_records() + gen.item_records() + gen.runeword_records()
    guides = gen.guide_records()
    hashes = dict(sorted(tables.hashes.items()))
    provenance = {
        "repository": "pd2rX tables (files/data)", "language": "enUS", "source_hashes": hashes,
        "revision": hashlib.sha256(json.dumps(hashes, sort_keys=True).encode()).hexdigest(),
        "warnings": dict(sorted(gen.warnings.items())),
    }
    for name, items in (("database.json", records), ("guides.json", guides)):
        if len({r["id"] for r in items}) != len(items):
            raise ValueError(f"duplicate record id in {name}")
    counts = {tab: len(rows) for tab, rows in sorted(group_by(records + guides, lambda r: r["tab"]).items())}
    return (
        {"schema_version": SCHEMA_VERSION, "provenance": provenance, "records": records},
        {"schema_version": SCHEMA_VERSION, "provenance": provenance, "records": guides},
        {"provenance": provenance, "raw_property_codes": provenance["warnings"], "counts": counts},
    )


def dump(value, indent=None):
    return json.dumps(value, ensure_ascii=False, indent=indent, separators=None if indent else (",", ":")) + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("out", type=Path, help="folder that receives database.json, guides.json and the report")
    parser.add_argument("--root", type=Path, default=ROOT, help="pd2rX checkout (default: this one)")
    parser.add_argument("--check", action="store_true", help="fail when OUT's files differ from the generated ones")
    args = parser.parse_args(argv)
    files = dict(zip(("database.json", "guides.json", "generation-report.json"), generate(args.root)))
    args.out.mkdir(parents=True, exist_ok=True)
    stale = []
    for name, content in files.items():
        text = dump(content, 2 if name.endswith("report.json") else None)
        target = args.out / name
        if args.check and (not target.exists() or target.read_text(encoding="utf-8") != text):
            stale.append(name)
        elif not args.check:
            target.write_text(text, encoding="utf-8", newline="\n")
    if stale:
        print(f"FAIL: {', '.join(stale)} differ from the tables; rerun without --check", file=sys.stderr)
        return 1
    print("counts:", json.dumps(files["generation-report.json"]["counts"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
