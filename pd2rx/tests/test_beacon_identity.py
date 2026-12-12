import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from beacon_identity import NAMES, check_strings, project, simulate, strings_after_upstream  # noqa: E402


def filler(record):
    return f"padding_{record}"


class TestBeaconIdentity(unittest.TestCase):
    def test_projected_start_holds_while_upstream_additions_replace_padding(self):
        base = ["vanilla", "upstream"]
        before = project(base, base, 4, ["Probe"], filler)
        after = project(base, [*base, "upstream_new", "upstream_newer"], 4, ["Probe"], filler)
        self.assertEqual(before, [*base, "padding_2", "padding_3", "Probe"])
        self.assertEqual(after, [*base, "upstream_new", "upstream_newer", "Probe"])

    def test_refuses_upstream_reordering_and_range_exhaustion(self):
        with self.assertRaisesRegex(ValueError, "prefix changed"):
            project(["A", "B"], ["B", "A"], 3, ["custom"], filler)
        with self.assertRaisesRegex(ValueError, "reached the custom range"):
            project(["A"], ["A", "B", "C"], 2, ["custom"], filler)

    def test_refuses_custom_and_padding_name_collisions(self):
        with self.assertRaisesRegex(ValueError, "custom identity collision"):
            project(["A"], ["A", "new"], 2, ["NEW"], filler)
        with self.assertRaisesRegex(ValueError, "padding identity collides"):
            project(["A"], ["A"], 2, ["padding_1"], filler)

    def test_refuses_string_id_and_key_collisions_independently(self):
        upstream = [(50001, "a"), (50002, "b")]
        check_strings(upstream, [(60000, "c")])
        with self.assertRaisesRegex(ValueError, "string ID collision"):
            check_strings(upstream, [(50002, "c")])
        with self.assertRaisesRegex(ValueError, "string key collision"):
            check_strings(upstream, [(60000, "b")])

    def test_per_run_projection_keeps_high_ids_stable_across_simulated_growth(self):
        report = simulate()
        self.assertEqual(set(report), set(NAMES) | {"strings"})
        self.assertGreater(report["skills"]["custom"], 511)
        self.assertGreater(report["itemstatcost"]["custom"], 511)
        for result in report.values():
            self.assertEqual(result["custom"], result["after_upstream"])

    def test_string_start_survives_upstream_growth_only_inside_the_reserve(self):
        strings = [(50001, "a"), (50002, "b")]
        custom = [(50006, "probe")]
        self.assertEqual(strings_after_upstream(strings, custom, 3), 50006)
        with self.assertRaisesRegex(ValueError, "reached the custom range"):
            strings_after_upstream(strings, custom, 4)
        with self.assertRaisesRegex(ValueError, "key collision"):
            strings_after_upstream(strings, [(50006, "pd2r_string_append_1")], 3)


if __name__ == "__main__":
    unittest.main()
