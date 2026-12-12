"""#1353: Dclone's skills draw in HD as D2R's Diablo's do. Every missile a Dclone skill creates (sub-missile chains
included) has the HD entry of the matching missile of Diablo's skill, and ground_fire_big draws Diablo's flame pillars
(an entity filtered on the source skill `DiabFire`) for `UberDiabFire` too."""
import json
import sys
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from reference_data import json_digest, load  # noqa: E402

HD = ROOT / "files/data/hd/missiles"
# Dclone's skill -> the D2R Diablo skill it copies (UberDiabSuperFire, UberDiabSummon and MonTeleport have none)
SKILLS = {"UberDiabWall": "DiabWall", "UberDiabFire": "DiabFire", "UberDiabLight": "DiabLight",
          "UberDiabCold": "DiabCold", "UberDiabRun": "DiabRun"}
MISSILE_COLS = ("srvmissile", "srvmissilea", "srvmissileb", "srvmissilec", "cltmissile", "cltmissilea",
                "cltmissileb", "cltmissilec", "cltmissiled")


def rows_from(text):
    lines = text.split("\n")
    head = lines[0].rstrip("\r").split("\t")
    return [dict(zip(head, ln.rstrip("\r").split("\t"))) for ln in lines[1:] if ln.strip()]


def pairs(mine, theirs, missiles_m, missiles_v):
    """(Dclone missile, Diablo missile) for the skill rows' missile columns and their sub-missile chains."""
    todo = [(mine[c], theirs[c]) for c in MISSILE_COLS if mine.get(c) or theirs.get(c)]
    seen = []
    while todo:
        m, v = todo.pop()
        if (m, v) in seen:
            continue
        seen.append((m, v))
        rm, rv = missiles_m.get(m, {}), missiles_v.get(v, {})
        todo += [(rm[c], rv.get(c, "")) for c in rm if "SubMissile" in c and (rm[c] or rv.get(c))]
    return seen


def reference(stock):
    skills = {r["skill"]: r for r in rows_from(stock.text("data/global/excel/skills.txt"))}
    skills = {name: {c: skills[name][c] for c in MISSILE_COLS} for name in SKILLS.values()}
    all_missiles = {r["Missile"]: r for r in rows_from(stock.text("data/global/excel/missiles.txt"))}
    vanilla = json.loads(stock.text("data/hd/missiles/missiles.json"))
    todo = [m for row in skills.values() for m in row.values() if m]
    missiles = {}
    for missile in todo:
        if missile in missiles:
            continue
        missiles[missile] = {c: v for c, v in all_missiles[missile].items() if "SubMissile" in c and v}
        todo.extend(missiles[missile].values())
    theirs = json.loads(stock.text("data/hd/missiles/ground_fire_big.json"))
    diablo = next(e for e in theirs["entities"] if e["name"] == "entity_vfx_diabloFire")
    want = json.dumps(diablo["components"]).replace('"DiabFire"', '"UberDiabFire"').replace("diabloFire", "uberDiabloFire")
    return {"skills": skills, "missiles": missiles, "hd": {m: json_digest(vanilla[m]) for m in missiles},
            "ground": json_digest({k: v for k, v in theirs.items() if k != "entities"}),
            "stock_entities": [json_digest(e) for e in theirs["entities"]],
            "new_components": json_digest(json.loads(want))}


class DcloneHdTests(unittest.TestCase):
    def test_missiles_match_diablos(self):
        data_tables.need(self)
        stock = load("checks")["dclone_ring_hd"]
        hd = json.loads((HD / "missiles.json").read_text(encoding="utf-8"))
        skills_m = {r["skill"]: r for r in data_tables.rows("skills")}
        skills_v = stock["skills"]
        missiles_m = {r["Missile"]: r for r in data_tables.rows("missiles")}
        missiles_v = stock["missiles"]
        for mine, theirs in SKILLS.items():
            for m, v in pairs(skills_m[mine], skills_v[theirs], missiles_m, missiles_v):
                with self.subTest(skill=mine, missile=m, diablo=v):
                    self.assertTrue(m and v, "the chains differ")
                    self.assertEqual(json_digest(hd.get(m)), stock["hd"][v])  # keys are case-sensitive
        # the nova has no Diablo counterpart: it keeps its legacy cel's model (#1361)
        self.assertEqual(hd["ubernova"], "expansion_baalsummonmissile")

    def test_ground_fire_big_adds_only_dclones_pillars(self):
        stock = load("checks")["dclone_ring_hd"]
        ours = json.loads((HD / "ground_fire_big.json").read_text(encoding="utf-8"))
        stock_entities = stock["stock_entities"]
        added = [e for e in ours["entities"] if json_digest(e) not in stock_entities]
        self.assertEqual(json_digest({k: v for k, v in ours.items() if k != "entities"}), stock["ground"])
        self.assertEqual([json_digest(e) for e in ours["entities"] if e not in added], stock_entities)
        self.assertEqual(len(added), 1)
        self.assertEqual(json_digest(added[0]["components"]), stock["new_components"])


if __name__ == "__main__":
    unittest.main()
