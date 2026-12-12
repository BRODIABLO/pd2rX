"""Replay the Soul loadout audit from retired Studio data and ReMoDDeD tables."""

import argparse
import csv
import hashlib
import json
import re
import struct
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DOC = ROOT / "pd2rx" / "docs" / "soul-skills.md"
EXCEL = ROOT / "files" / "data" / "global" / "excel"
LINES = ("amamon", "sormon", "necmon", "palmon", "barmon", "drumon", "assmon")
SOUL_IDS = {f"{line}{tier}" for line in LINES for tier in range(1, 11)}
AMAZON_NAMES = {"Charged Strike", "Lightning Strike", "Lightning Fury", "Inner Sight",
                "Plague Javelin", "Penetrate"}
SKILL_FIELDS = (
    "aitype", "aibonus", "charclass", "srvstfunc", "srvdofunc", "srvstopfunc", "cltstfunc", "cltdofunc",
    "cltstopfunc", "range", "monanim", "anim", "seqnum", "seqtrans", "LineOfSight", "TargetableOnly",
    "SearchEnemyXY", "SearchEnemyNear", "SearchOpenXY", "TargetAlly", "TargetPet", "requiresweapon",
    "itypea1", "itypeb1", "weapsel", "restrict", "State1", "localdelay", "globaldelay",
    "SrcDam", "HitShift", "EType", "MinDam", "MaxDam", "EMin", "EMax", "ELen",
    "aurafilter", "aurastate", "auratargetstate", "auralencalc", "aurarangecalc",
    "passivestate", "summon", "pettype", "petmax", "summode", "srvoverlay", "castoverlay",
)
SKILL_PREFIXES = ("srvmissile", "cltmissile", "aurastat", "auraevent", "passivestat", "passivecalc",
                  "sumskill", "sumsk", "calc", "Param", "MinLev", "MaxLev", "EMinLev", "EMaxLev",
                  "ELevLen", "DmgSym", "EDmgSym", "ELenSym")
MISSILE_LINKS = ("SubMissile", "HitSubMissile", "CltSubMissile", "CltHitSubMissile", "ExplosionMissile")


def studio_rows(root, table, key):
    data = json.loads((root / f"{table}.json").read_text(encoding="utf-8-sig"))
    return {row["fields"][key]: row["fields"] for row in data["records"] if row["fields"].get(key)}


def tsv_rows(root, table, key):
    with (root / f"{table}.txt").open(encoding="utf-8-sig", newline="") as source:
        reader = csv.DictReader(source, delimiter="\t", quoting=csv.QUOTE_NONE)
        return {row[key]: row for row in reader if row.get(key)}


def donor_ai_types(path):
    data = path.read_bytes()
    (count,) = struct.unpack_from("<I", data)
    stride = 644
    if count != 763 or len(data) != 4 + count * stride or data[6:13] != b"Attack\0":
        raise ValueError("skills.bin is not the audited ReMoDDeD 81914 table")
    skills = {}
    for offset in range(4, len(data), stride):
        record = data[offset:offset + stride]
        name = record[2:34].split(b"\0", 1)[0].decode("ascii", errors="replace")
        ai_type = record[624]
        (ai_bonus,) = struct.unpack_from("<h", record, 626)
        skills[name] = (ai_type, ai_bonus)
    return skills


def slot_values(row, slot):
    name, mode, level = (row.get(field, "") or "" for field in (f"Skill{slot}", f"Sk{slot}mode", f"Sk{slot}lvl"))
    return name, mode, "" if not name and level == "0" else level


def slots(row):
    return tuple(slot_values(row, slot) for slot in range(1, 9))


def documented_loadouts(path):
    """Read the ordered skill rows in the seven loadout sections."""
    loadouts = {}
    line = None
    for text in path.read_text(encoding="utf-8").splitlines():
        section = re.fullmatch(r"### .* \(`(\w+)`\)", text)
        if section and section[1] in LINES:
            line = section[1]
            loadouts[line] = []
        elif line and text.startswith("| `"):
            _, donor, ai_type, candidate, strategy, *_ = [field.strip() for field in text.split("|")]
            loadouts[line].append((donor.strip("`"), int(ai_type), candidate.strip("`"), strategy))
        elif text.startswith("## "):
            line = None
    return loadouts


def verify_roster(studio, donor, skills, donor_skills, destination, loadouts):
    """Cross-check every slot, its mode and level, and every documented template."""
    counts = Counter()
    for line in LINES:
        mapping = loadouts[line]
        documented = [name for name, *_ in mapping]
        for tier in range(1, 11):
            key = f"{line}{tier}"
            source = studio[key]
            if source["AI"] != "ShadowMasterNoInit" or donor[key]["AI"] != "ShadowMaster":
                raise ValueError(f"{key} has an unexpected AI")
            variant = slots(source)
            if variant != slots(donor[key]):
                raise ValueError(f"{key} has divergent slots: Studio={variant}, donor={slots(donor[key])}")
            if [name for name, _, _ in variant if name] != documented:
                raise ValueError(f"{key} differs from the documented slot order: {documented}")
            for name, mode, level in variant:
                if not name:
                    continue
                counts[name] += 1
                expected_level = 20 if key == "sormon1" and name == "SumMeteor" else 2 * tier
                if not mode or int(level) != expected_level:
                    raise ValueError(f"{key} {name} unexpected mode or level")
        for name, ai_type, candidate, strategy in mapping:
            if name not in skills or donor_skills[name][0] != ai_type or candidate not in destination:
                raise ValueError(f"{line} {name} unexpected skill or aitype")
            if strategy not in {"Equivalent", "Dedicated", "Substitution"}:
                raise ValueError(f"{line} {name} has no documented strategy")

    exact_names = set(counts) & destination.keys()
    if exact_names != AMAZON_NAMES or any(destination[name]["aitype"] for name in exact_names):
        raise ValueError("The six exact Amazon matches with blank aitype have drifted")
    if (len(counts), sum(counts.values()), counts["SumCharge"]) != (44, 460, 30):
        raise ValueError(f"Unexpected roster totals: {counts}")
    studio_ai = {name: int(skills[name].get("aitype") or 0) for name in counts}
    if studio_ai != {name: donor_skills[name][0] for name in counts}:
        raise ValueError("The retired Studio and donor aitype values have drifted")
    return counts


def skill_trace(name, skills, missiles, monsters, states):
    row = skills[name]
    print(f"  {name} [id={row.get('*Id', 'see Studio row')}, aitype={row.get('aitype') or 'blank'}]: " + "  ".join(
        f"{field}={value}" for field, value in row.items()
        if value not in (None, "", "0") and (field in SKILL_FIELDS or field.startswith(SKILL_PREFIXES))
    ))
    for field in ("aurastate", "auratargetstate", "passivestate"):
        state = row.get(field)
        if not state:
            continue
        entry = states.get(state)
        if entry is None:
            raise ValueError(f"{name}: missing {field} {state}")
        print(f"    {field}={state} group={entry.get('group') or '-'}")
    summon = row.get("summon")
    if summon:
        monster = monsters[summon]
        print(f"    summon={summon} AI={monster['AI']} Skill1/2={slots(monster)[:2]}")
    missile_names = {value for field, value in row.items() if value and field.startswith(("srvmissile", "cltmissile"))}
    for slot in range(1, 6):
        emitter = row.get(f"sumskill{slot}")
        if emitter:
            emitter_row = skills[emitter]
            print(f"    granted={emitter} level={row.get(f'sumsk{slot}calc')} "
                  f"server-do={emitter_row.get('srvdofunc') or '-'}")
            missile_names.update(value for field, value in emitter_row.items()
                                 if value and field.startswith(("srvmissile", "cltmissile")))
    seen = set()
    while missile_names:
        missile = min(missile_names)
        missile_names.remove(missile)
        if missile in seen:
            continue
        seen.add(missile)
        entry = missiles.get(missile)
        if entry is None:
            raise ValueError(f"{name}: unresolved missile {missile}")
        links = {field: value for field, value in entry.items() if value and field.startswith(MISSILE_LINKS)}
        missile_names.update(links.values())
        print(f"    {missile}: do={entry.get('pSrvDoFunc')} hit={entry.get('pSrvHitFunc')} "
              f"damage={entry.get('pSrvDmgFunc')} source={entry.get('Skill')} range={entry.get('Range')} "
              f"element={entry.get('EType')} next-delay={entry.get('NextDelay')} {links}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--studio", type=Path, required=True, help="retired My Reimagined source/tables directory")
    parser.add_argument("--donor", type=Path, required=True, help="ReMoDDeD RMD-MP excel directory")
    parser.add_argument("--trace", action="store_true", help="print source and destination skill/monster/missile paths")
    args = parser.parse_args()

    studio = studio_rows(args.studio, "monstats", "Id")
    donor = tsv_rows(args.donor, "monstats", "Id")
    old_skills = studio_rows(args.studio, "skills", "skill")
    skills = tsv_rows(EXCEL, "skills", "skill")
    loadouts = documented_loadouts(DOC)
    donor_skills = donor_ai_types(args.donor / "skills.bin")
    counts = verify_roster(studio, donor, old_skills, donor_skills, skills, loadouts)
    if any(studio[key]["Sk4mode"] != ("SC" if key == "assmon1" else "A1")
           for key in SOUL_IDS if key.startswith("assmon")):
        raise ValueError("Assassin Cloak animation exception has drifted")
    exact = set(counts) & skills.keys()
    print(f"{len(SOUL_IDS)} variants, {sum(counts.values())} occupied slots, {len(counts)} distinct names "
          f"({len(exact)} exact matches, {len(counts) - len(exact)} without exact matches)")
    print(f"SumCharge: {counts['SumCharge']} slots across Amazon, Paladin, Barbarian")
    print("Special cases: sormon1 Meteor level 20; assmon1 Cloak SC, subsequent tiers A1")
    inputs = [
        *(args.studio / f"{table}.json" for table in ("monstats", "skills", "missiles", "states")),
        args.donor / "monstats.txt",
        args.donor / "skills.bin",
        *(EXCEL / f"{table}.txt" for table in ("monstats", "skills", "missiles", "states")),
    ]
    for path in inputs:
        print(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path}")
    if not args.trace:
        return
    old_missiles = studio_rows(args.studio, "missiles", "Missile")
    old_states = studio_rows(args.studio, "states", "state")
    missiles = tsv_rows(EXCEL, "missiles", "Missile")
    states = tsv_rows(EXCEL, "states", "state")
    monsters = tsv_rows(EXCEL, "monstats", "Id")
    for line, mapping in loadouts.items():
        print(line)
        for name, _, candidate, _ in mapping:
            skill_trace(name, old_skills, old_missiles, studio, old_states)
            skill_trace(candidate, skills, missiles, monsters, states)


if __name__ == "__main__":
    main()
