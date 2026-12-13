"""#171: modkit validation is mandatory. Invalid data and validator crashes fail the build.

The hosted PR gate's validator exit handling is covered in test_hosted_workflow.
"""
import json
import re
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

TOOLS = Path(__file__).resolve().parents[1]
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
import pd2_table  # noqa: E402,F401  (puts the toolkit on sys.path)
import modkit.__main__ as cli  # noqa: E402
import yaml  # noqa: E402  (PyYAML: every test setup installs it, CONTRIBUTING.md)

# A minimal data guide and base install: monstats NameStr must name a string key.
GUIDE = {"monstats": [{"name": "Id", "type": {"type": "text"}}, {"name": "NameStr", "type": {"type": "string"}}]}
STRINGS = [{"id": 1, "Key": "Zombie"}]
VALID = "zombie\tZombie\n"
INVALID = "zombie\tZombie\nnobody\tNoSuchKey\n"


class ValidatorExitCode(unittest.TestCase):
    """`modkit build` and `modkit validate` through the CLI's main: its return is the process exit code."""

    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp, True)
        data = self.tmp / "base" / "data"
        guide = data / "global/dataguide/data/files"
        guide.mkdir(parents=True)
        for table, fields in {**GUIDE, "enums": []}.items():
            (guide / f"{table}.js").write_text("var x = " + json.dumps({"fields": fields}) + ";", "utf-8")
        (data / "global/excel/base").mkdir(parents=True)
        (data / "global/excel/base/skillcalc.txt").write_text("code\n", "latin-1")
        (data / "global/excel/monstats.txt").write_text("Id\tNameStr\n" + VALID, "latin-1")
        (data / "local/lng/strings").mkdir(parents=True)
        (data / "local/lng/strings/ui.json").write_text(json.dumps(STRINGS), "utf-8")
        self.base = SimpleNamespace(root=self.tmp / "base", fetch=lambda prefixes: self.fail(f"fetched {prefixes}"))
        self.project = self.tmp / "mod"
        self.project.mkdir()
        shutil.copy(ROOT / "mod.json", self.project / "mod.json")  # this mod's own flags and pluginValues

    def modkit(self, cmd, monstats=None):
        """The build step only writes monstats (None: nothing), so no game is needed."""

        class Build:
            def __init__(self, project, _base):
                self.out, self.log, self.warnings = project / "out/data", [], []

            def run(self):
                if monstats is not None:
                    (self.out / "global/excel").mkdir(parents=True, exist_ok=True)
                    (self.out / "global/excel/monstats.txt").write_text("Id\tNameStr\n" + monstats, "latin-1")

        if cmd == "validate":
            Build(self.project, None).run()
        with mock.patch.object(cli, "Base", lambda _game: self.base), mock.patch("modkit.project.Build", Build):
            return cli.main([cmd, str(self.project)])

    def test_valid_data_passes(self):
        for cmd in ("build", "validate"):
            with self.subTest(cmd=cmd):
                self.assertEqual(self.modkit(cmd, VALID), 0)

    def test_invalid_data_is_rejected(self):
        for cmd in ("build", "validate"):
            with self.subTest(cmd=cmd):
                self.assertEqual(self.modkit(cmd, INVALID), 1)
                self.assertIn("NoSuchKey", (self.project / "out/validation.md").read_text("utf-8"))

    def test_validator_crash_is_not_a_pass(self):  # no built tables: it raises, so `python -m modkit` exits non-zero
        for cmd in ("build", "validate"):
            with self.subTest(cmd=cmd), self.assertRaises(FileNotFoundError):
                self.modkit(cmd)


def step(text, name):
    m = re.search(rf"^      - name: {re.escape(name)}\r?\n(.*?)(?=^      - |\Z)", text, re.M | re.S)
    if not m:
        raise AssertionError(f"no step {name}")
    return m.group(1)


class ValidationIsMandatory(unittest.TestCase):
    workflows = {p.name: p.read_text(encoding="utf-8") for p in (ROOT / ".github/workflows").glob("*.yml")}

    def test_workflows_parse(self):  # an unparsable workflow starts no job, so its checks never run
        for name, text in self.workflows.items():
            with self.subTest(name=name):
                self.assertIsInstance(yaml.safe_load(text), dict)

    def test_nothing_skips_validation(self):
        for path in [*(ROOT / ".github/workflows").glob("*.yml"), *TOOLS.glob("*.ps1"), *TOOLS.glob("*.py")]:
            self.assertNotIn("--no-validate", path.read_text(encoding="utf-8"), path.name)

    def test_release_build_fails_on_validation(self):
        release = self.workflows["release.yml"]
        build = step(release, "Companions and build")
        self.assertIn('py -3 -m modkit build .; if ($LASTEXITCODE) { throw', build)
        self.assertNotIn("continue-on-error", build)
        self.assertNotIn("modkit validate", release)  # no separate step that could be softened again


if __name__ == "__main__":
    unittest.main()
