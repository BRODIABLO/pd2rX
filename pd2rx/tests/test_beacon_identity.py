import unittest

from pd2rx.tools.beacon_identity import NAMES, check_strings, project, simulate


def filler(record):
    return f"padding_{record}"


class TestBeaconIdentity(unittest.TestCase):
    def test_upstream_additions_replace_padding_without_moving_custom_rows(self):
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

    def test_pd2rx_tables_support_a_high_id_offline_probe(self):
        report = simulate()
        self.assertEqual(set(report), set(NAMES) | {"strings"})
        self.assertGreater(report["skills"]["custom"], 511)
        self.assertGreater(report["itemstatcost"]["custom"], 511)
        for result in report.values():
            self.assertEqual(result["custom"], result["after_upstream"])


if __name__ == "__main__":
    unittest.main()
