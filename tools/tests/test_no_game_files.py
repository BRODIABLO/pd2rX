"""No game install, CASC, save or dump files in git (ADR 0007): the only committed game data is the built files/data/."""
import hashlib
import re
import tempfile
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DIRS = ("pd2-data/", "generated/", "d2r-data/", "dist/", "coverage/", "out/", "import/")
EXT = {".mpq", ".casc", ".idx", ".exe", ".dll", ".pdb", ".dmp", ".mdmp", ".d2s", ".d2i", ".ctlo", ".key",
       ".ma0", ".ma1", ".ma2", ".ma3"}
CASC = re.compile(r"(^|/)(data\.\d{3}|\.build\.info|shmem)$", re.I)
TOP = {".claude", ".github", ".gitignore", ".gitattributes", ".ignore", "AGENTS.md", "CLAUDE.md", "CHANGELOG.md", "GLOSSARY.md",
       "README.md", "CONTRIBUTING.md", "SECURITY.md", "changelog.d", "companions", "docs", "files", "merge", "mod.json", "pd2-baseline.json",
       "pd2-import.txt", "plugin", "release.toml", "tests", "toolkit.version", "tools", "check_public.allow", "ruff.toml", ".d2r-project.toml",
       "LICENSE", "NOTICE.md", "art", "pd2rx"}


# Only these exact project plugin paths and reviewed builds may be tracked.
FILTER = "plugin/loot-filter/loot-filter.dll"
FILTER_SHA256 = "1903cd8a116090fd3ee14e07b927bab28e140616a2b67864368ceb6402f561e9"
RECAP = "plugin/death-recap/death-recap.dll"
COMPENDIUM = "plugin/compendium/d2rl-ruffneckk-pd2rx-compendium.dll"  # plugin/compendium/README.md
REVIEWED = {FILTER: FILTER_SHA256, RECAP: "3949ac97c4f6a1e6b9fa24883c0fa803992aa069c2130b2b256281642dd5f061",
            COMPENDIUM: "6e4990a55a8f2d1e8f2413f0661d9b0776b0333b8dba0beb283cc2f6eeb24f75",
            "plugin/stash-page-grid/stash-page-grid.dll":  # plugin/stash-page-grid/README.md
                "9297954b4aff494f92f84257625c5ae85cce88d28fc966aa1d185f690ad1a20b",
            "plugin/auto-pickup/d2rl-ruffneckk-auto-pickup.dll":  # plugin/auto-pickup/README.md
                "e4fbaff53cb2020d2b3537626923ee35a0db47b90e14bf8d9358d41d974792cb",
            "pd2rx/companions/cathedral-flight.dll":  # pd2rx/companions/cathedral/README.md
                "2177d7c1bf76098b525db420a78391874303c1d9f7577244dabc118f0495e4a9",
            "pd2rx/companions/left-click-auras/left-click-auras.dll":  # pd2rx/companions/left-click-auras/README.md
                "9db9e7379366be7ee20a4ca91db271d9587a0463f117bb17a3761d23384acd9e",
            "pd2rx/companions/d2r-ragdoll/d2r-ragdoll.dll":  # pd2rx/companions/d2r-ragdoll/README.md
                "9a1a7f08bdc4ccfb864b30c4f742150d79780145677aef37559f2bb3769be3c7"}


def reviewed_plugin(root: Path, path: str) -> bool:
    dll = root / path
    return (path in REVIEWED and not dll.is_symlink() and dll.is_file()
            and hashlib.sha256(dll.read_bytes()).hexdigest() == REVIEWED[path])


def offenders(paths: list[str], root: Path = ROOT) -> list[str]:
    return [p for p in paths if p.startswith(DIRS) or CASC.search(p)
            or (Path(p).suffix.lower() in EXT and not reviewed_plugin(root, p))
            or (p.split("/")[0] not in TOP and not re.fullmatch(r"release/notes/[^/]+\.md", p))
            or (p.startswith("files/") and not p.startswith("files/data/"))]


class NoGameFiles(unittest.TestCase):
    def test_rules(self):
        bad = ["pd2-data/x.txt", "generated/data/a.txt", "a/b.d2s", "x/data.012", "x/.build.info", "out/data/a.txt",
               "import/a.txt", "dumps/D2R.DMP", "plugin/core.dll", "newtop/a.txt", "files/other/a.txt", "patches/010-a.json",
               "release/notes/game.dll", "release/other.md", "release/notes/nested/file.md"]
        good = ["files/data/global/excel/skills.txt", "files/data/hd/x.sprite", "merge/art/items/a.png", "tools/x.py",
                "release/notes/0.2.5-alpha.md"]
        self.assertEqual(offenders(bad + good), bad)

    def test_only_reviewed_filter_at_its_exact_path(self):
        self.assertEqual(offenders([FILTER]), [])
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dll = root / FILTER
            dll.parent.mkdir(parents=True)
            self.assertEqual(offenders([FILTER], root), [FILTER])
            data = (ROOT / FILTER).read_bytes()
            dll.write_bytes(data + b"x")
            other = "plugin/loot-filter/other.dll"
            (root / other).write_bytes(data)
            self.assertEqual(offenders([FILTER, other], root), [FILTER, other])

    def test_recap_is_the_reviewed_build(self):
        self.assertEqual(offenders([RECAP]), [])
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dll = root / RECAP
            dll.parent.mkdir(parents=True)
            dll.write_bytes((ROOT / FILTER).read_bytes())
            self.assertEqual(offenders([RECAP], root), [RECAP])

    def test_tracked_tree(self):
        try:
            files = subprocess.run(["git", "-C", str(ROOT), "ls-files"], capture_output=True, text=True,
                                   check=True).stdout.splitlines()
        except (OSError, subprocess.CalledProcessError):
            self.skipTest("not a git checkout")
        self.assertEqual(offenders(files), [], "game install, save, dump or unlisted files are tracked (ADR 0007)")


if __name__ == "__main__":
    unittest.main()
