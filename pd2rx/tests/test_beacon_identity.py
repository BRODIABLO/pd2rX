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


class TestSoulPointRecipes(unittest.TestCase):
    """The Beacon's Soul Points save in 11 bits with Save Add 10, so 2037 is the largest value a save keeps."""

    ROOT = Path(__file__).resolve().parents[2] / "files" / "data" / "global" / "excel"

    def rows(self, table, key):
        lines = (self.ROOT / table).read_text(encoding="utf-8").splitlines()
        head = lines[0].split("\t")
        return [dict(zip(head, line.split("\t"))) for line in lines[1:] if line.split("\t")[0].startswith(key)]

    def test_soul_points_saved_cap_is_2037(self):
        stat = next(r for r in self.rows("itemstatcost.txt", "pd2rx_soul_points"))
        self.assertEqual((1 << int(stat["Save Bits"])) - 1 - int(stat["Save Add"]), 2037)

    def test_no_deposit_can_pass_the_saved_cap(self):
        deposits = self.rows("cubemain.txt", "pd2rX Beacon - Deposit")
        self.assertEqual(len(deposits), 20)
        for row in deposits:
            # op 16: the input's stat (param) must be at most value; the deposit then adds at most mod 1 max.
            self.assertEqual((row["op"], row["param"]), ("16", "671"), row["description"])
            self.assertLessEqual(int(row["value"]) + int(row["mod 1 max"]), 2037, row["description"])

    def test_forge_needs_200_points_and_takes_200(self):
        (forge,) = self.rows("cubemain.txt", "pd2rX Beacon - Forge")
        self.assertEqual((forge["op"], forge["param"], forge["value"]), ("15", "671", "200"))
        self.assertEqual((forge["mod 1 min"], forge["mod 1 max"], forge["output b"]), ("-200", "-200", "ft1"))


if __name__ == "__main__":
    unittest.main()
