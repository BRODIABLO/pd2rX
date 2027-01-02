"""Tests for pd2rx/tools/push_detached.py, with a fixture repository, a bare remote and a stand-in gate hook."""

import contextlib
import io
import os
import shutil
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

import git_fixture

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import push_detached  # noqa: E402

CHILD_READS = ("pd2rx/tools/push_detached.py",)  # the worker these tests start (pd2rx/tools/proofs.py)

# the gate of the fixture: it waits for the file `open` when told to, and fails when a file `refuse` exists
HOOK = """#!/bin/sh
echo "gate: running"
while [ -f "$FIXTURE/hold" ]; do sleep 0.1; done
[ -f "$FIXTURE/refuse" ] && { echo "FAIL Marker"; exit 1; }
exit 0
"""


class DetachedPush(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
        self.addCleanup(self.tmp.cleanup)
        self.folder = Path(self.tmp.name)
        self.repo, remote = self.folder / "repo", self.folder / "remote.git"
        self.repo.mkdir()
        # the tool and its worker use this Git environment, free of the desktop's injected configuration
        self.enterContext(mock.patch.dict(os.environ, git_fixture.sanitized_env(FIXTURE=self.folder.as_posix()),
                                          clear=True))
        self.git("init", "-q", "--bare", str(remote))
        self.git("init", "-q", "-b", "work")
        self.git("config", "user.email", "t@t")
        self.git("config", "user.name", "t")
        self.git("remote", "add", "origin", str(remote))
        hook = self.repo / "pd2rx" / "hooks" / "pre-push"
        hook.parent.mkdir(parents=True)
        hook.write_text(HOOK, encoding="utf-8", newline="\n")
        hook.chmod(0o755)
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "first")
        self.addCleanup(self.drain)

    def git(self, *args):
        return git_fixture.run(["git", "-C", str(self.repo), *args], capture_output=True, text=True, check=True).stdout.strip()

    def pushed(self) -> str:
        return self.git("ls-remote", "origin", "refs/heads/work").split("\t")[0]

    def call(self, *argv):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            code = push_detached.main(list(argv), self.repo)
        self.output = out.getvalue()
        return code

    def drain(self):
        """Let a held push end before the folder goes."""
        (self.folder / "hold").unlink(missing_ok=True)
        folder = push_detached.records_folder(self.repo)
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline and any(push_detached.held(p) for p in folder.glob("*.running")):
            time.sleep(0.1)

    def finish(self):
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline:
            code = self.call("--status")
            if code != push_detached.RUNNING:
                return code
            time.sleep(0.1)
        self.fail("the push did not end")

    def record(self) -> Path:
        return push_detached.newest(self.repo, "work")

    def text(self, suffix):
        return push_detached.part(self.record(), suffix).read_text(encoding="utf-8", errors="replace")

    def test_a_push_runs_the_gate_after_its_caller_returned_and_records_the_result(self):
        (self.folder / "hold").write_text("", encoding="utf-8")
        self.assertEqual(self.call(), 0, self.output)
        self.assertEqual(self.call("--status"), push_detached.RUNNING)
        self.assertEqual(self.pushed(), "")
        (self.folder / "hold").unlink()
        self.assertEqual(self.finish(), 0, self.output)
        self.assertEqual(self.pushed(), self.git("rev-parse", "HEAD"))
        self.assertEqual(self.text(".exit").strip(), "0")
        self.assertIn("gate: running", self.text(".log"))

    def test_a_failed_gate_step_pushes_nothing_and_the_exit_code_says_so(self):
        (self.folder / "refuse").write_text("", encoding="utf-8")
        self.call()
        self.assertEqual(self.finish(), 1)
        self.assertNotEqual(self.text(".exit").strip(), "0")
        self.assertIn("FAIL Marker", self.text(".log"))
        self.assertEqual(self.pushed(), "")

    def test_the_hook_runs_even_when_the_clone_names_no_hooks_folder(self):
        self.git("config", "core.hooksPath", str(self.folder / "nowhere"))
        (self.folder / "refuse").write_text("", encoding="utf-8")
        self.call()
        self.assertEqual(self.finish(), 1)
        self.assertEqual(self.pushed(), "")

    def test_skipping_the_gate_is_refused(self):
        for flag in ("--no-verify", "--no-veri"):
            self.assertEqual(self.call("--", flag, "origin", "work"), 2)
        shutil.rmtree(self.repo / "pd2rx")
        self.assertEqual(self.call(), 2)
        self.assertIsNone(self.record())

    def test_status_reads_this_branch_only(self):
        folder = push_detached.records_folder(self.repo)
        folder.mkdir(parents=True)
        for branch in ("pre-work", "work-extended", "work-12345678"):
            name = f"20260101-000000000000-{push_detached.identity(branch)}-abcdef12-1.log"
            (folder / name).write_text("x", encoding="utf-8")
        self.assertIsNone(self.record())
        self.assertNotEqual(push_detached.identity("fix/work"), push_detached.identity("fix-work"))

    def test_status_reads_the_push_started_last_not_the_log_written_last(self):
        folder = push_detached.records_folder(self.repo)
        folder.mkdir(parents=True)
        for stamp, code in (("20260101-000000000000", 0), ("20260101-000001000000", 1)):
            record = folder / f"{stamp}-{push_detached.identity('work')}-12345678-1"
            push_detached.part(record, ".log").write_text("x", encoding="utf-8")
            push_detached.part(record, ".exit").write_text(f"{code}\n", encoding="utf-8")
        os.utime(push_detached.part(folder / f"20260101-000000000000-{push_detached.identity('work')}-12345678-1", ".log"))
        self.assertEqual(self.call("--status"), 1)

    def test_a_push_whose_process_died_is_a_failure(self):
        folder = push_detached.records_folder(self.repo)
        folder.mkdir(parents=True)
        name = f"20260101-000000000000-{push_detached.identity('work')}-12345678-1.log"
        (folder / name).write_text("x", encoding="utf-8")
        self.assertEqual(self.call("--status"), 1)
        self.assertIn("ended without a result", self.output)


if __name__ == "__main__":
    unittest.main()
