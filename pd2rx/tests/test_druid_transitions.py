"""Druid run timing against D2R 3.4.95032 and the belt-corrected MR stride."""

import hashlib
import json
from pathlib import Path
import unittest


DRUID = Path(__file__).resolve().parents[2] / "files/data/hd/character/player/druid"
STOCK_GRAPH = "484076b319fe0fe1e596cfafb5b6f3d4923f02f9901ed2c8d4d56959e6decf32"
MR_BANK = "77dc8e25ecda285e1d0e5bea5ce49d205a0c57a1759c7b2605cd727e8dc0e478"


class DruidTransitions(unittest.TestCase):
    def test_only_start_and_stop_fades_change(self):
        graph = json.loads((DRUID / "druid_state_machine.json").read_bytes())
        names = {s["stateId"]: s["_name"] for s in graph["states"]}
        # Both zones use the same stop clip, which finishes in the field stance.
        expected = {
            ("Neutral", "Run_Start"): (0.2, 0.225),
            ("TownNeutral", "Run_Start"): (0.2, 0.24),
            ("Run", "Run_Stop"): (0.1, 0.13),
            ("Run_Stop", "Neutral"): (0.1, 0.15),
            ("Run_Stop", "TownNeutral"): (0.1, 0.24),
            ("Neutral", "Run"): (0.2, 0.225),
            ("TownNeutral", "Run"): (0.2, 0.24),
            ("Run", "Neutral"): (0.2, 0.24),
            ("Run", "TownNeutral"): (0.2, 0.24),
        }
        for group in graph["transitions"]:
            for item in group["settings"]:
                route = names[group["from"]], names[item["to"]]
                if route in expected:
                    stock, tuned = expected.pop(route)
                    self.assertEqual(item["crossfadeSeconds"], tuned, route)
                    item["crossfadeSeconds"] = stock
        self.assertFalse(expected, f"Missing Druid transitions: {expected}")
        # Character-select look-arounds play the idle loop instead (quiet-select-fidgets).
        states = {s["_name"]: s for s in graph["states"]}
        for name, clip in (("CS_Fidget01", "hth_fe_neutral_unselected_fidget01"),
                           ("CS_Fidget02", "hth_fe_neutral_unselected_fidget02")):
            self.assertEqual(states[name]["animationBindings"], {"hth": ["hth_fe_neutral_unselected"]}, name)
            states[name]["animationBindings"] = {"hth": [clip]}
        restored = json.dumps(graph, separators=(",", ":")).encode()
        self.assertEqual(hashlib.sha256(restored).hexdigest(), STOCK_GRAPH)

    def test_preserve_measured_run_and_belt_motion(self):
        bank = DRUID / "animation/combined.animations"
        self.assertEqual(hashlib.sha256(bank.read_bytes()).hexdigest(), MR_BANK)
