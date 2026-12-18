"""Protect the Paladin run blends and keep normal attacks separate from Smite."""

import csv
import hashlib
import json
from pathlib import Path
import unittest


DATA = Path(__file__).resolve().parents[2] / "files/data"
ASSETS = DATA / "hd/character/player/paladin"
# D2R 3.4.95032. Compare against the original graph after undoing only the eight
# overrides, so an upstream change to an unrelated state cannot silently disappear.
STOCK_SHA256 = "8c59d8a1f416fa247cf7bf8ea6e36c7c1a5a00b9a03aaf2749ed21449b42441e"


class PaladinTransitions(unittest.TestCase):
    def test_attack_and_smite_use_distinct_player_modes(self):
        with (DATA / "global/excel/skills.txt").open(encoding="utf-8-sig", newline="") as source:
            skills = {row["*Id"]: row for row in csv.DictReader(source, delimiter="\t")}
        for skill_id, name, mode in (("0", "Attack", "A1"), ("97", "Smite", "S1")):
            with self.subTest(skill=name):
                row = skills[skill_id]
                self.assertEqual((row["skill"], row["anim"], row["seqtrans"]), (name, mode, mode))

    def test_normal_swings_cannot_select_smite(self):
        # MR routed nine Attack2 styles to *_skill1. Check the second swing even
        # though the Attack skill starts in A1, and follow each alias to its file.
        graph = json.loads((ASSETS / "paladin_state_machine.json").read_bytes())
        clips = {item["name"]: item["filename"] for item in graph["animations"]}
        styles = set("hth 1hs 1ht 2hs 2ht bow xbw stf 1js 1jt 1ss 1st ht1 ht2".split())
        for mode, name in ((7, "Attack1"), (8, "Attack2"), (13, "Skill1")):
            states = [s for s in graph["states"] if s["modeId"] == mode]
            self.assertEqual([s["_name"] for s in states], [name])
            bindings = states[0]["animationBindings"]
            self.assertEqual(set(bindings), styles)
            for style, aliases in bindings.items():
                with self.subTest(state=name, style=style):
                    expected = [f"{style}_{name.lower()}"]
                    if name == "Attack1" and style == "hth":
                        expected.append("hth_attack2")
                    self.assertCountEqual(aliases, expected)
                    for alias in aliases:
                        path = f"data/hd/character/player/paladin/animation/{alias}.animation"
                        self.assertEqual(clips[alias], path)

    def test_only_locomotion_blends_change(self):
        raw = (ASSETS / "paladin_state_machine.json").read_bytes()
        graph = json.loads(raw)
        names = {state["stateId"]: state["_name"] for state in graph["states"]}
        expected = {
            ("Neutral", "Run_Start"): (0.2, 0.14),
            ("TownNeutral", "Run_Start"): (0.2, 0.255),
            ("Neutral", "Run"): (0.2, 0.225),
            ("TownNeutral", "Run"): (0.2, 0.225),
            ("Run", "Run_Stop"): (0.1, 0.24),
            ("Run", "Run_Stop_Town"): (0.2, 0.24),
            ("Run", "Neutral"): (0.2, 0.24),
            ("Run", "TownNeutral"): (0.2, 0.24),
        }
        for group in graph["transitions"]:
            for item in group["settings"]:
                route = names[group["from"]], names[item["to"]]
                if route not in expected:
                    continue
                original, tuned = expected.pop(route)
                self.assertEqual(item["crossfadeSeconds"], tuned, route)
                encoded = json.dumps(item, separators=(",", ":")).encode()
                self.assertEqual(raw.count(encoded), 1, route)
                restored = dict(item, crossfadeSeconds=original)
                raw = raw.replace(encoded, json.dumps(restored, separators=(",", ":")).encode())
        self.assertFalse(expected, f"Missing transitions: {expected}")
        # Character-select look-arounds play the idle loop instead (quiet-select-fidgets).
        for name, clip in (("CE_Fidget01", "hth_fe_neutral_unselected_fidget01"),
                           ("CE_Fidget02", "hth_fe_neutral_unselected_fidget02")):
            start = raw.index(f'"_name":"{name}"'.encode())
            idle = b'"animationBindings":{"hth":["hth_fe_neutral_unselected"]}'
            at = raw.index(idle, start)
            self.assertLess(at, raw.find(b'"_name":', start + 1), name)
            raw = raw[:at] + f'"animationBindings":{{"hth":["{clip}"]}}'.encode() + raw[at + len(idle):]
        self.assertEqual(hashlib.sha256(raw).hexdigest(), STOCK_SHA256)


if __name__ == "__main__":
    unittest.main()
