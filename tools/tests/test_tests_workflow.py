"""#2886: execute tests.yml's pre-checkout cleanup against synthetic Windows paths."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[2]
STEPS = yaml.safe_load((ROOT / ".github/workflows/tests.yml").read_text("utf-8"))["jobs"]["unit"]["steps"]
CLEANUP = next(step for step in STEPS if step.get("name") == "Drop cache junction")
SHELL = shutil.which("pwsh") or shutil.which("powershell")


class TestsWorkflow(unittest.TestCase):
    def test_cleanup_errors_are_not_ignored_and_checkout_uses_node24(self):
        self.assertFalse(CLEANUP.get("continue-on-error", False))
        self.assertIn("actions/checkout@v5", [step.get("uses") for step in STEPS])

    @unittest.skipUnless(os.name == "nt" and SHELL, "needs Windows junctions and PowerShell")
    def test_cleanup_preserves_real_directories_and_junction_targets(self):
        for kind in ("missing", "directory", "junction", "broken-junction"):
            with self.subTest(kind=kind), tempfile.TemporaryDirectory(prefix="l2886-") as tmp:
                root = Path(tmp)
                cache = root / "pd2-data"
                target = root / "shared cache"
                target.mkdir()
                sentinel = target / "keep.txt"
                sentinel.write_text("shared data", encoding="utf-8")
                if kind == "directory":
                    cache.mkdir()
                    (cache / "keep.txt").write_text("checkout data", encoding="utf-8")
                elif "junction" in kind:
                    link = subprocess.run([SHELL, "-NoProfile", "-Command",
                                           "New-Item -ItemType Junction -Path pd2-data -Target (Join-Path (Get-Location) 'shared cache') | Out-Null"],
                                          cwd=root, capture_output=True, text=True, timeout=30)
                    self.assertEqual(link.returncode, 0, link.stdout + link.stderr)
                    if kind == "broken-junction":
                        sentinel.unlink()
                        target.rmdir()
                result = subprocess.run([SHELL, "-NoProfile", "-Command", "$ErrorActionPreference = 'Stop'\n" + CLEANUP["run"]],
                                        cwd=root, capture_output=True, text=True, timeout=30)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                if kind == "directory":
                    self.assertEqual((cache / "keep.txt").read_text("utf-8"), "checkout data")
                else:
                    self.assertFalse(os.path.lexists(cache), "the junction itself must be removed")
                if kind != "broken-junction":
                    self.assertEqual(sentinel.read_text("utf-8"), "shared data")


if __name__ == "__main__":
    unittest.main()
