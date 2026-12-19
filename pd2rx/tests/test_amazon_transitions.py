"""Guard the Amazon overrides and every unrelated D2R 3.4.95032 state and binding."""
from pathlib import Path
import hashlib
import json
import unittest


ASSETS = Path(__file__).resolve().parents[2] / "files/data/hd/character/player/amazon"
STOCK = "a0e3dbfa44ba081039a274a85f390b8fecb0bc15d20ad4ff07cd361640d6c3ea"
STYLES = ("hth", "bow", "1hs", "1ht", "stf", "2hs", "2ht", "xbw")
BLENDS = {
    ("Neutral", "Run"): (0.2, 0.23),
    ("TownNeutral", "Run"): (0.2, 0.23),
    ("Run", "Neutral"): (0.2, 0.23),
    ("Run", "TownNeutral"): (0.2, 0.23),
    ("Run", "Stop_Run"): (0.05, 0.15),
    ("Run", "Stop_Run_Town"): (0.05, 0.15),
    ("Stop_Run", "Neutral"): (0.05, 0.25),
    ("Neutral", "Start_Run"): (0.05, 0.15),
    ("Stop_Run_Town", "TownNeutral"): (0.01, 0.1),
    ("Stop_Run_Town", "Run"): (0.01, 0.2),
    ("Run", "Walk"): (0.2, 0.23),
    ("Run", "TownWalk"): (0.2, 0.23),
    ("Walk", "Run"): (0.2, 0.23),
    ("TownWalk", "Run"): (0.2, 0.23),
    ("Run", "Attack1"): (0.0, 0.067),
    ("Walk", "Attack1"): (0.0, 0.067),
    ("TownNeutral", "Start_Run"): (0.2, 0.26),
    ("Attack1", "Run"): (0.1, 0.15),
}


class AmazonTransitions(unittest.TestCase):
    def test_only_expected_fades_change(self):
        raw = (ASSETS / "amazon_state_machine.json").read_bytes()
        graph = json.loads(raw)
        states = {s["stateId"]: s["_name"] for s in graph["states"]}
        remaining = BLENDS.copy()
        for group in graph["transitions"]:
            for item in group["settings"]:
                pair = states[group["from"]], states[item["to"]]
                if pair not in remaining:
                    continue
                old, new = remaining.pop(pair)
                self.assertEqual(item["crossfadeSeconds"], new, pair)
                encoded = json.dumps(item, separators=(",", ":")).encode()
                self.assertEqual(raw.count(encoded), 1, pair)
                original = dict(item, crossfadeSeconds=old)
                raw = raw.replace(encoded, json.dumps(original, separators=(",", ":")).encode())
        self.assertFalse(remaining)
        # Field and town look-arounds play the idle loop instead; character creation keeps its own.
        for name, idle, clip in (("Fidget01", "neutral", "fidget_01"), ("Fidget02", "neutral", "fidget_02"),
                                 ("Town_Fidget01", "townneutral", "town_fidget_01"),
                                 ("Town_Fidget02", "townneutral", "town_fidget_02"),
                                 ("Town_Fidget03", "townneutral", "town_fidget_03")):
            bound = json.dumps({s: [f"{s}_{idle}"] for s in STYLES}, separators=(",", ":"))
            start = raw.index(f'"_name":"{name}"'.encode())
            at = raw.index(f'"animationBindings":{bound}'.encode(), start)
            self.assertLess(at, raw.find(b'"_name":', start + 1), name)
            stock = json.dumps({s: [f"{s}_{clip}"] for s in STYLES}, separators=(",", ":"))
            raw = raw[:at] + raw[at:].replace(bound.encode(), stock.encode(), 1)
        self.assertEqual(hashlib.sha256(raw).hexdigest(), STOCK)

    def test_bow_binding_and_stock_stance_bank(self):
        graph = json.loads((ASSETS / "amazon_state_machine.json").read_bytes())
        states = {s["_name"]: s for s in graph["states"]}
        for name in ("Attack1", "Attack2", "Strafe_FirstAttack", "Strafe_FollowUpAttack"):
            self.assertEqual(states[name]["animationBindings"]["bow"], ["bow_attack1"])
        # MR runs, starts and stops; 1ht/2ht/bow_neutral and bow_attack1 point at stock D2R curves.
        digest = hashlib.sha256((ASSETS / "animation/combined.animations").read_bytes()).hexdigest()
        self.assertEqual(digest, "512ac62f0a6bd7ba5f740b0dc2469f626a30d21e795bd318ec58f62eb5cce1ca")


if __name__ == "__main__":
    unittest.main()
