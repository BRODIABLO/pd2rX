"""BRODIABLO/Diablo#1433: pd2rX's object functions reach their rows through the SDK, never through D2R's operate table."""
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PLUGIN = ROOT / "plugin"
GENERATOR = PLUGIN / "core-rules" / "sdk_functions" / "function_rows.py"
EXCEL = ROOT / "files" / "data" / "global" / "excel"
BOUND = {23, 35, 60, 64}  # the OperateFn numbers Replace and Wrap take


def rows() -> dict[str, tuple[int, int]]:
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder) / "function_rows.inc"
        subprocess.run([sys.executable, "-B", str(GENERATOR), str(EXCEL), str(out)], check=True, capture_output=True)
        text = out.read_text(encoding="utf-8")
    return {key: (int(row), int(number)) for row, number, key in re.findall(r'^OBJECT_ROW\((\d+), (\d+), "([^"]+)"\)$', text, re.M)}


class ObjectFunctions(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.rows = rows()

    def test_no_source_writes_the_operate_table(self) -> None:
        sources = [p for p in PLUGIN.rglob("*") if p.suffix in (".cpp", ".h") and "build" not in p.relative_to(PLUGIN).parts]
        self.assertTrue(sources)
        users = [str(p.relative_to(ROOT)) for p in sources
                 if re.search(r"Object(Operate|Init)Table|0x23a51c0", p.read_text(encoding="utf-8", errors="replace"), re.I)]
        self.assertEqual(users, [])

    def test_rows_name_the_objects_the_functions_serve(self) -> None:
        for key, want in {"xactportal_red": (587, 60), "xactportal_grey": (598, 60), "TaintedSunMapEventAltar": (596, 35),
                          "ForceShardAltar": (614, 35), "Sacrifice Altar": (621, 35), "zharportal_blue": (601, 64),
                          "zharportal_red": (602, 64), "ZharTomeObject": (603, 64), "LucionChest": (623, 4)}.items():
            self.assertEqual(self.rows.get(key), want, key)

    def test_bound_rows_fit_the_loaders_numbers(self) -> None:
        # numbers 75 to 255; each bound row takes one per table bank (LoD and RotW)
        bound = [key for key, (_, number) in self.rows.items() if number in BOUND]
        self.assertGreater(len(bound), len(BOUND))
        self.assertLessEqual(2 * len(bound), 181)


if __name__ == "__main__":
    unittest.main()
