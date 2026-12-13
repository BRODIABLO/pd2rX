"""The HD unit and state-machine copies of D2R's diablo match D2R's originals, bar the intended edits (#1228)."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from reference_data import digest, json_digest, load  # noqa: E402

ENEMY = "data/hd/character/enemy/"

# lucion is no copy since its authored art (#570)
# copy -> (D2R original unit, original state machine, the copy's state machine, intended state edits, added states)
# edits: stateId -> the fields that may differ; added: stateIds the copy adds (with their transitions)
COPIES = {
    "uberdiablonew": ("diablo", "diablo/diablo_state_machine.json", "uberdiablonew/uberdiablonew_state_machine.json",
                      {i: {"skillIndex"} for i in (21, 22, 23)}, set()),  # PD2's skill 615 for D2R's 198
}


def mine(rel):
    return json.loads((ROOT / "files/data/hd/character/enemy" / rel).read_text("utf-8-sig"))


def state_digest(sm, edits, added):
    return {
        "properties": json_digest({k: v for k, v in sm.items() if k not in ("states", "transitions")}),
        "states": {str(s["stateId"]): json_digest({k: v for k, v in s.items() if k not in edits.get(s["stateId"], ())})
                   for s in sm["states"] if s["stateId"] not in added},
        "transitions": {str(g["from"]): json_digest({**g, "settings": [i for i in g["settings"] if i["to"] not in added]})
                        for g in sm["transitions"] if g["from"] not in added},
    }


def reference(stock):
    out = {}
    for name, (orig, sm_o, sm_c, edits, added) in COPIES.items():
        unit = json.loads(stock.text(ENEMY + orig + ".json"))
        sm = json.loads(stock.text(ENEMY + sm_o))
        out[name] = {"unit": digest(json.dumps(unit).replace(ENEMY + sm_o, ENEMY + sm_c).encode("utf-8")),
                     "machine": state_digest(sm, edits, added)}
    return out


class HdUnitCopyTests(unittest.TestCase):
    def test_units_differ_only_in_the_state_machine_path(self):
        stock = load("checks")["hd_unit_copies"]
        for name in COPIES:
            with self.subTest(name):
                self.assertEqual(digest(json.dumps(mine(name + ".json")).encode("utf-8")), stock[name]["unit"])

    def test_state_machines_differ_only_in_the_intended_edits(self):
        stock = load("checks")["hd_unit_copies"]
        for name, (_, _, sm_c, edits, added) in COPIES.items():
            with self.subTest(name):
                self.assertEqual(state_digest(mine(sm_c), edits, added), stock[name]["machine"])


if __name__ == "__main__":
    unittest.main()
