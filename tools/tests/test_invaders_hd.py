"""The seven Invader HD units wear their player class (#1215): monsters.json keys, the generated files, the clips and the tokens."""
import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import data_tables  # noqa: E402
import pd2_invaders_hd as gen  # noqa: E402
from reference_data import digest, json_digest, load, python_digest  # noqa: E402

HD = ROOT / "files/data/hd/character"


def unit(cls):
    return json.loads((HD / f"enemy/invader{cls}.json").read_text("utf-8"))


def attachment_inputs():
    return json_digest({mid: [row[c] for c in gen.SLOTS] for mid, row in gen.monstats2().items()})


def reference(stock):
    outputs, clips = {}, {}
    rows, items = gen.monstats2(), gen.item_paths(stock)
    for mid, (cls, basew) in gen.CLASSES.items():
        outputs[cls] = {rel: digest(json.dumps(obj, separators=(",", ":")).encode("utf-8"))
                        for rel, obj in gen.build(stock, cls, basew, rows[mid], items).items()}
        machine = json.loads(stock.text(f"data/hd/character/player/{cls}/{cls}_state_machine.json"))
        clips[cls] = sorted(json_digest(a["name"]) for a in machine["animations"])
    return {"generator": python_digest(Path(gen.__file__)), "attachments": attachment_inputs(),
            "outputs": outputs, "clips": clips}


class InvaderHdTests(unittest.TestCase):
    def test_monsters_json_keys_are_the_exact_ids(self):
        keys = json.loads((HD / "monsters.json").read_text("utf-8"))
        for mid, (cls, _) in gen.CLASSES.items():
            self.assertEqual(keys[mid], f"invader{cls}")
            self.assertTrue((HD / f"enemy/invader{cls}.json").is_file())

    def test_unit_points_at_the_player_skeleton_and_its_own_state_machine(self):
        for cls in (c for c, _ in gen.CLASSES.values()):
            with self.subTest(cls):
                u = unit(cls)
                comps = {c["type"]: c for c in u["entities"][0]["components"]}
                self.assertEqual(comps["SkeletonDefinitionComponent"]["filename"],
                                 f"data/hd/character/player/{cls}/skeleton/{cls}.skeleton")
                sm = comps["UnitRootComponent"]["state_machine_filename"]
                self.assertTrue((ROOT / "files" / sm).is_file(), sm)

    def test_every_rollable_token_has_an_attachment(self):
        rows = gen.monstats2()
        for mid, (cls, _) in gen.CLASSES.items():
            with self.subTest(cls):
                have = {(c["part"], c["variant"]) for e in unit(cls)["entities"] for c in e["components"]
                        if c["type"] == "UnitPartComponent"}
                for col, (part, _) in gen.SLOTS.items():
                    for tok in filter(None, rows[mid][col].split(",")):
                        if tok not in ("nil", "lit", "med", "hvy"):
                            self.assertIn((part, tok), have)

    def test_output_matches_the_generator(self):
        stock = load("checks")["invaders_hd"]
        self.assertEqual(python_digest(Path(gen.__file__)), stock["generator"], "regenerate changed Invader outputs")
        self.assertEqual(attachment_inputs(), stock["attachments"], "regenerate changed Invader attachments")
        for cls, files in stock["outputs"].items():
            for rel, expected in files.items():
                with self.subTest(cls + rel):
                    p = HD / "enemy" / (f"invader{cls}.json" if rel == "" else f"invader{cls}/{rel}")
                    self.assertEqual(digest(p.read_text("utf-8").encode("utf-8")), expected)

    def test_every_class_ear_and_the_warlocks_is_an_item(self):  # #1712: invader_ear.h proves the 1 in 8 itself
        header = (ROOT / "plugin/common/invader_ear.h").read_text("utf-8")
        ears = re.findall(r'Code\("(\w{4})"\)', header)
        misc = {r["code"]: r for r in data_tables.rows("misc")}
        self.assertEqual([misc[c]["name"].removeprefix("Invader Ear ") for c in ears],
                         [cls.capitalize() for cls, _ in gen.CLASSES.values()] + ["Warlock"])
        own = ("name", "code", "alternategfx", "namestr", "invfile", "spelldescstr")

        def alike(c):
            return {k: v for k, v in misc[c].items() if k not in own}
        self.assertEqual(alike("ivew"), alike("ivep"), "type, price and stack rules as the other ears")

    def test_every_clip_exists_in_the_class_state_machine(self):
        stock = load("checks")["invaders_hd"]
        for cls, _ in gen.CLASSES.values():
            with self.subTest(cls):
                have = set(stock["clips"][cls])
                sm = json.loads((HD / f"enemy/invader{cls}/invader{cls}_state_machine.json").read_text("utf-8"))
                for st in sm["states"]:
                    for names in st["animationBindings"].values():
                        self.assertTrue({json_digest(name) for name in names} <= have, names)
                    if st["modeId"] in gen.MODES:
                        self.assertTrue(st["animationBindings"], st["name"])

    def test_sequence_skills_have_a_body_clip(self):
        # #2284: an SQ skill with no state draws the body in its bind pose
        for cls, skills in gen.SEQ.items():
            sm = json.loads((HD / f"enemy/invader{cls}/invader{cls}_state_machine.json").read_text("utf-8"))
            names = {a["name"] for a in sm["animations"]}
            for skill in skills:
                with self.subTest(cls=cls, skill=skill):
                    sts = [s for s in sm["states"] if s["modeId"] == 14 and s["skillIndex"] == skill]
                    self.assertTrue(sts)
                    for s in sts:
                        self.assertTrue(s["animationBindings"]["hth"])
                        self.assertLessEqual(set(s["animationBindings"]["hth"]), names)
                        self.assertTrue(any(g["from"] == s["stateId"] for g in sm["transitions"]))

    def test_death_plays_the_hand_to_hand_clip(self):
        # #2301: a player dies hand-to-hand only; a weapon death clip leaves the invader frozen, T-posed or gone
        for cls in (c for c, _ in gen.CLASSES.values()):
            sm = json.loads((HD / f"enemy/invader{cls}/invader{cls}_state_machine.json").read_text("utf-8"))
            for s in (s for s in sm["states"] if s["modeId"] in (0, 12)):
                with self.subTest(cls=cls, state=s["name"]):
                    self.assertTrue(all(c.startswith("hth_") for v in s["animationBindings"].values() for c in v))


if __name__ == "__main__":
    unittest.main()
