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
RECAP = "plugin/death-recap/death-recap.dll"
COMPENDIUM = "plugin/compendium/d2rl-ruffneckk-pd2rx-compendium.dll"  # plugin/compendium/README.md
REVIEWED = {RECAP: "3949ac97c4f6a1e6b9fa24883c0fa803992aa069c2130b2b256281642dd5f061",
            COMPENDIUM: "8ce4e2361aa6ea922cc29d7835f1c4b6c52d65d41702093b13cd381adadf146c",
            "plugin/stash-page-grid/stash-page-grid.dll":  # plugin/stash-page-grid/README.md
                "a8316604f202ddbb9131d2287e7810b38880114b9d7a289f77c7be4db9b818ff",
            "plugin/auto-pickup/d2rl-ruffneckk-auto-pickup.dll":  # plugin/auto-pickup/README.md
                "a308a79fe0975f2959009b9a728edbd76fcce46b529ab8574e4286dfce6ffa6d",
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

    def test_only_reviewed_dll_at_its_exact_path(self):
        self.assertEqual(offenders([RECAP]), [])
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dll = root / RECAP
            dll.parent.mkdir(parents=True)
            self.assertEqual(offenders([RECAP], root), [RECAP])
            data = (ROOT / RECAP).read_bytes()
            dll.write_bytes(data + b"x")
            other = "plugin/death-recap/other.dll"
            (root / other).write_bytes(data)
            self.assertEqual(offenders([RECAP, other], root), [RECAP, other])

    def test_no_loot_filter_dll_is_tracked(self):
        # Ours is built from plugin/ruff-loot-filter; PD2R's must not come back with a merge (BRODIABLO/Diablo#1932)
        tracked = subprocess.run(["git", "-C", str(ROOT), "ls-files"], capture_output=True, text=True).stdout.splitlines()
        for path in ["plugin/loot-filter/loot-filter.dll", *(p for p in tracked if p.lower().endswith("filter.dll"))]:
            self.assertNotIn(path, tracked)
            self.assertNotIn(path, REVIEWED)

    def test_recap_is_the_reviewed_build(self):
        self.assertEqual(offenders([RECAP]), [])
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dll = root / RECAP
            dll.parent.mkdir(parents=True)
            dll.write_bytes((ROOT / COMPENDIUM).read_bytes())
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
