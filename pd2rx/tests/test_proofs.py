"""Tests for pd2rx/tools/proofs.py: a pull request leaves a test module out only when nothing it used changed."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "pd2rx" / "tools"), str(ROOT / "pd2rx" / "tests")]
import git_fixture  # noqa: E402
import proofs  # noqa: E402

CHILD_READS = ("pd2rx/tools/proofs.py",)
FILES = {"data/a.txt": "a", "data/b.txt": "b", "data/deep/c.txt": "c", "lib/helper.py": "VALUE = 1\n", "other.txt": "o",
         ".gitignore": "*.tmp\n"}
# What a process does with the repository as its current folder, recorded.
RECORD = """
import json, os, sys
from pathlib import Path
import proofs
repo, out = sys.argv[1:3]
os.chdir(repo)
recorder = proofs.Recorder(repo)
recorder.start()
exec(sys.argv[3])
Path(out).write_text(json.dumps(recorder.seen()), encoding="utf-8")
"""
GIT = ("import subprocess; run = lambda *a, **k: subprocess.run(a, capture_output=True, **k); import tempfile, shutil; "
       "temp = tempfile.mkdtemp(); ")


class Proofs(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.temp = Path(temp.name)
        cls.repo = cls.temp / "repo"
        for name, text in FILES.items():
            path = cls.repo / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
        for args in (["init", "-q"], ["add", "-A"], ["-c", "user.name=t", "-c", "user.email=t@t", "commit", "-qm", "x"]):
            git_fixture.run(["git", "-C", str(cls.repo), "-c", "core.autocrlf=false", *args], check=True, capture_output=True)
        cls.tree = proofs.Tree.of(cls.repo)

    def record(self, code, children=None):
        """(proof, doubt) of a process that runs `code` in the repository."""
        out = self.temp / "seen.json"
        # its temporary folder is not the repository's parent: what a test writes there is of no interest
        own = self.temp / "own"
        own.mkdir(exist_ok=True)
        env = dict(os.environ, PYTHONPATH=str(ROOT / "pd2rx" / "tools"), TEMP=str(own), TMP=str(own), TMPDIR=str(own))
        done = subprocess.run([sys.executable, "-B", "-c", RECORD, str(self.repo), str(out), code], env=env, capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        seen = {**json.loads(out.read_text(encoding="utf-8")), "children": children}
        return proofs.make(seen, self.tree, "common")

    def after(self, change):
        """The tree with `change`: {path: new blob, or None for a deleted file}."""
        files = {**self.tree.files, **change}
        return proofs.Tree({path: blob for path, blob in files.items() if blob})

    def runs_after(self, proof, change):
        return proofs.changed(proof, self.after(change), "common", self.repo)

    def test_each_way_to_use_a_file_is_followed(self):
        """For each: the code, changes that must run it again, and changes that must not."""
        edit, new, gone = {"data/a.txt": "2"}, {"data/new.txt": "1"}, {"data/b.txt": None}
        for code, again, left_out in (
                ("open('data/a.txt').read()", [edit, {"data/a.txt": None}], [new, gone, {"other.txt": "2"}]),
                ("import shutil, tempfile; shutil.copy2('data/a.txt', tempfile.mkdtemp())", [edit], [new]),
                ("os.path.getsize('data/a.txt')", [edit], [new]),
                ("Path('data/a.txt').exists()", [{"data/a.txt": None}], [edit, new]),
                ("os.path.isfile('data/new.txt')", [new], [edit, gone]),
                ("Path('data/new.txt').is_file()", [new], [edit]),
                ("os.listdir('data')", [new, gone], [edit, {"data/deep/d.txt": "1"}]),
                ("list(Path('data').rglob('*.txt'))", [new, gone, {"data/deep/d.txt": "1"}], [edit, {"lib/x.py": "1"}]),
                ("sys.path.insert(0, 'lib'); import helper", [{"lib/helper.py": "2"}, {"lib/helper/__init__.py": "1"}, {"lib/json.py": "1"}],
                 [{"lib/unrelated.py": "1"}, edit]),
                (GIT + "run('git', 'ls-files', 'data')", [new, gone], [edit, {"lib/x.py": "1"}]),
                (GIT + "run('git', 'ls-files')", [new, {"lib/x.py": "1"}], [edit]),
                (GIT + "run('git', 'check-ignore', 'x.tmp')", [{".gitignore": "2"}], [edit, new]),
        ):
            proof, doubt = self.record(code)
            with self.subTest(code):
                self.assertEqual(doubt, "")
                self.assertEqual(proofs.changed(proof, self.tree, "common", self.repo), "")
                self.assertEqual(proofs.changed(proof, self.tree, "another Python", self.repo), "the run itself")
                for change in again:
                    self.assertTrue(self.runs_after(proof, change), change)
                for change in left_out:
                    self.assertEqual(self.runs_after(proof, change), "", change)

    def test_what_cannot_be_followed_gives_no_proof(self):
        outside = self.temp / "outside.txt"
        outside.write_text("x", encoding="utf-8")
        python = "run(sys.executable, '-c', 'pass'"
        for code, doubt in (
                (GIT + f"{python})", "runs "), (GIT + f"{python}, {str(self.repo)!r}, cwd=temp)", "runs "),
                (GIT + f"{python}, cwd=temp, env=dict(os.environ, AT={str(self.repo)!r}))", "runs "),
                (GIT + "run('git', 'log', '-1')", "runs git log"), (GIT + "run('git', 'ls-files', '--others')", "runs git ls-files"),
                ("os.system('exit 0')", "os.system"), ("open('.git/HEAD').read()", "reads .git"),
                (f"open({str(outside)!r}).read()", "reads "), ("open('data/made.txt', 'w').close(); os.remove('data/made.txt')", "writes data/made.txt"),
        ):
            with self.subTest(code):
                self.assertIn(doubt, self.record(code)[1])

    def test_python_keeping_its_compiled_files_is_no_doubt(self):
        # CI runs without -B: each module then writes its .pyc files, each by a rename (run 53212381406)
        self.addCleanup(shutil.rmtree, self.repo / "data/__pycache__", ignore_errors=True)
        code = "sys.dont_write_bytecode = False; sys.path.insert(0, 'data'); import kept"
        (self.repo / "data/kept.py").write_text("", encoding="utf-8")
        self.addCleanup((self.repo / "data/kept.py").unlink)
        doubt = self.record(code)[1]
        self.assertTrue(list((self.repo / "data/__pycache__").glob("kept.*.pyc")))
        self.assertNotIn("__pycache__", doubt)

    def test_a_program_in_a_folder_of_its_own_is_no_doubt(self):
        for code in ("run(sys.executable, '-c', 'pass', cwd=temp)", "run('git', 'init', '-q', temp); run('git', '-C', temp, 'status')"):
            with self.subTest(code):
                self.assertEqual(self.record(GIT + code)[1], "")

    def test_child_reads_stand_for_the_programs_and_must_exist(self):
        code = GIT + "run(sys.executable, '-c', 'pass')"
        proof, doubt = self.record(code, ["other.txt", "data/"])
        self.assertEqual(doubt, "")
        for change in ({"other.txt": "2"}, {"data/deep/c.txt": "2"}, {"data/new.txt": "1"}):
            self.assertTrue(self.runs_after(proof, change), change)
        self.assertEqual(self.runs_after(proof, {"lib/helper.py": "2"}), "")
        self.assertIn("CHILD_READS names gone/", self.record(code, ["gone/"])[1])

    def test_an_untracked_file_is_a_doubt_and_ends_a_proof_that_missed_it(self):
        proof, _ = self.record("Path('made.txt').exists()")
        made = self.repo / "made.txt"
        made.write_text("x", encoding="utf-8")
        self.addCleanup(made.unlink)
        self.assertEqual(proofs.changed(proof, self.tree, "common", self.repo), "made.txt")
        self.assertIn("made.txt, which is not tracked", self.record("open('made.txt').read()")[1])

    def test_local_changes_give_no_tree(self):
        path = self.repo / "other.txt"
        self.addCleanup(path.write_text, FILES["other.txt"], encoding="utf-8")
        path.write_text("changed here", encoding="utf-8")
        self.assertIsNone(proofs.Tree.of(self.repo))

    def test_the_store_finds_any_proof_that_holds_and_survives_a_broken_one(self):
        store = proofs.Store(self.temp / "store", "pd2rx/tests")
        self.assertIn("no passing run", store.holds("test_x", self.tree, "common", self.repo))
        self.assertEqual(store.seconds("test_x"), float("inf"))  # unknown, so it starts first
        proof, _ = self.record("open('data/a.txt').read()")
        store.keep("test_x", proof, 2.5)
        self.assertEqual(store.seconds("test_x"), 2.5)
        newer = self.after({"data/a.txt": "2"})
        self.assertEqual(store.holds("test_x", newer, "common", self.repo), "data/a.txt changed")
        store.keep("test_x", {**proof, "opened": {**proof["opened"], "data/a.txt": "2"}}, 2.0)
        (store.at / "test_x" / "broken.json").write_text("{", encoding="utf-8")
        for tree in (self.tree, newer):
            self.assertEqual(store.holds("test_x", tree, "common", self.repo), "")

    def test_the_files_every_proof_depends_on_are_tracked(self):
        tree = proofs.Tree.of(ROOT)
        if tree is None:
            self.skipTest("the checkout has local changes")
        self.assertEqual([path for path in proofs.SHARED if not tree.state(path)], [])


if __name__ == "__main__":
    unittest.main()
