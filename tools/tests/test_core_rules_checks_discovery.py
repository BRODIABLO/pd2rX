"""Run the game registry and check logic with simulated observations through the toolkit runner."""

import importlib
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))


class RuntimeGameChecks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            toolkit = __import__("pd2_table").toolkit(ROOT)
        except (ValueError, ImportError, OSError) as exc:
            raise unittest.SkipTest(f"no toolkit: {exc}") from exc
        sys.path[:0] = [str(toolkit / "testing"), str(ROOT / "tests/game")]
        cls.harness = importlib.import_module("game_checks")
        cls.rules = importlib.import_module("core_rules_checks")
        cls.observe = importlib.import_module("runtime_observations")
        for path in sorted((ROOT / "tests/game").glob("*_checks.py")):
            importlib.import_module(path.stem)

    def run_checks(self, names, game, data_dir=None):
        with tempfile.TemporaryDirectory() as temp:
            cfg = {
                "runs": {"screenshots_dir": "screenshots"},
            }
            # A real toolkit Context uses only these config methods for an injected game.
            class Config(dict):
                def check_slot_number(self, number):
                    return number

                def is_slot_one(self, number):
                    return number == 1

                def run_dir(self, _run_id):
                    return temp

                def mod_dir(self, _slot):
                    return str(data_dir or temp)

                def mod_folder(self):
                    return "pd2"

            report = self.harness.run(names, 2, Config(cfg), game, run_id="runtime-test", out=lambda _: None)
            return [(result.status, result.message) for result in report.results]

    def test_exact_registry(self):
        expected = {
            "core_rules_checks": {"core-rules-loads", "core-rules-no-crash", "items-installed", "cube-installed",
                                  "bash-knockback", "desecrate-corpses-hide", "corruption-one-press"},
            "core_rules_skill_checks": {"golem-count", "valkyrie-power-strike", "split-throw-client-cast",
                                        "double-throw-client-cast", "combustion-cast"},
            "lightning_javelin_checks": {"lightning-bolt", "lightning-fury"},
            "nova_orb_checks": {"thunder-storm-nova"},
        }
        by_module = {}
        names = {path.stem for path in (ROOT / "tests/game").glob("*_checks.py")}
        self.assertEqual(names, expected.keys())
        for name, info in self.harness.REGISTRY.items():
            if info.fn.__module__ in names:
                by_module.setdefault(info.fn.__module__, set()).add(name)
        self.assertEqual(by_module, expected)
        self.assertIn("core-rules", self.harness.REGISTRY["core-rules-loads"].tags)

    def test_installation_statuses(self):
        slots, rules, total = self.rules._skill_registry()
        self.assertGreater(total, slots + rules)  # PD2R_RULE_N expands to multiple attempts
        skills = f"skills {total}/{total} installed ({slots} slots, {rules} rules); 0 partial, 0 failed"
        names = ["core-rules-loads", "items-installed", "cube-installed"]
        game = Mock()
        game.console_text.return_value = f"{skills}\nitems 24/24 installed: rows\ncube 1/1 installed: executor"
        self.assertEqual([status for status, _ in self.run_checks(names, game)], ["pass"] * 3)
        game.console_text.return_value = (
            skills.replace(f"{total}/", f"{total - 1}/").replace("0 failed", "1 failed")
            + "\nitems 23/24 installed: one failed\ncube off: unknown image"
        )
        statuses = self.run_checks(names, game)
        self.assertEqual([status for status, _ in statuses], ["fail"] * 3)
        self.assertIn("unknown image", statuses[2][1])

    def test_bash_checks_fresh_reply_and_handles_low_samples(self):
        game = Mock()
        for text, status, message in (
            ("bash hits 40, knockbacks 20", "pass", "50%"),
            ("bash hits 40, knockbacks 1", "fail", "1 knockbacks in 40 hits"),
            ("bash hits 5, knockbacks 2", "skip", "need 30"),
            ("no counters", "fail", "missing counters"),
        ):
            with self.subTest(text=text):
                game.console_text.return_value = text
                result, = self.run_checks(["bash-knockback"], game)
                self.assertEqual(result[0], status)
                self.assertIn(message, result[1])

    def test_timed_counters_require_new_activity(self):
        for check, fmt, before, after, status in (
            ("desecrate-corpses-hide", "desecrates {}, client 4, corpses hidden {}", (4, 20), (5, 25), "pass"),
            ("desecrate-corpses-hide", "desecrates {}, client 4, corpses hidden {}", (4, 20), (5, 20), "fail"),
            ("desecrate-corpses-hide", "desecrates {}, client 4, corpses hidden {}", (4, 20), (4, 20), "skip"),
            ("corruption-one-press", "corruption roll rows {}, one-press outcomes {}", (4, 4), (5, 5), "pass"),
            ("corruption-one-press", "corruption roll rows {}, one-press outcomes {}", (4, 4), (5, 4), "fail"),
            ("corruption-one-press", "corruption roll rows {}, one-press outcomes {}", (4, 4), (4, 4), "skip"),
        ):
            with self.subTest(check=check, after=after):
                game = Mock()
                game.console_text.side_effect = [fmt.format(*before), fmt.format(*after)]
                with patch.object(self.rules, "time", SimpleNamespace(sleep=Mock())):
                    result, = self.run_checks([check], game)
                self.assertEqual(result[0], status, result[1])

    def test_crash_check_requires_a_live_game_and_rejects_artifacts_and_faults(self):
        game = Mock()
        game.crash_files.return_value = ["preexisting.txt"]
        for running, new, log, status in (
            (True, [], "core-rules: 1 loaded (mod pd2)", "pass"),
            (False, [], "core-rules: 1 loaded (mod pd2)", "fail"),
            (True, ["fresh.txt"], "core-rules: 1 loaded (mod pd2)", "fail"),
            (True, [], "core-rules: 1 loaded (mod pd2)\ncore-rules: FAULT in plugin", "fail"),
            (True, [], "", "fail"),
        ):
            with self.subTest(running=running, new=new, log=log):
                game.is_running.return_value = running
                game.new_crash_files.return_value = new
                with patch.object(self.rules, "plugin_log", return_value=log):
                    result, = self.run_checks(["core-rules-no-crash"], game)
                self.assertEqual(result[0], status, result[1])
                game.new_crash_files.assert_called_with(["preexisting.txt"])

    def test_live_cast_counts_only_new_units_of_the_installed_row(self):
        probe_module = self.observe.unit_probe
        with tempfile.TemporaryDirectory() as temp:
            data = Path(temp) / "pd2.mpq/data/global/excel"
            data.mkdir(parents=True)
            (data / "missiles.txt").write_text("Missile\tskill\nother\tx\nlightningjavelin\ty\n", encoding="latin-1")
            for new, status in (({20: 1}, "pass"), ({20: 1, 21: 1}, "fail"), ({}, "fail")):
                with self.subTest(new=new):
                    game = Mock()
                    probe = Mock()
                    probe.missiles.side_effect = [{10: 1}, {10: 1, 30: 0, **new}]
                    probe.__enter__ = Mock(return_value=probe)
                    probe.__exit__ = Mock()
                    def bursts(check_probe, row, seconds):
                        # Keep the toolkit collector and stop its clock after one sample.
                        clock = iter((0, 0.01, 0.01, seconds + 1))
                        return real_bursts(check_probe, row, seconds, clock=lambda: next(clock), sleep=lambda _: None)

                    real_bursts = probe_module.bursts
                    with (patch.object(probe_module.UnitProbe, "for_slot", return_value=probe),
                          patch.object(probe_module, "bursts", side_effect=bursts)):
                        result, = self.run_checks(["lightning-bolt"], game, temp)
                    self.assertEqual(result[0], status, result[1])
                    game.click.assert_called_once_with(0.6, 0.45, "right")


if __name__ == "__main__":
    unittest.main()
