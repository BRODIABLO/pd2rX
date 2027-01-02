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

# A remote helper that, like git's own for HTTPS, is handed the refspec after the gate and resolves its source then.
# It sends to the bare remote without a hook, since the gate already ran in the push that called it.
HELPER = """#!/bin/sh
while read -r line; do
    case "$line" in
        capabilities) printf 'push\\n\\n' ;;
        list*) git ls-remote "$2" | tr '\\t' ' ' | grep -v ' HEAD$'; echo ;;
        "push "*) batch=1; spec=${line#push }
            git -c core.hooksPath=/dev/null push -q "$2" "$spec" >&2 && echo "ok ${spec#*:}" || echo "error ${spec#*:} failed"
            ;;
        "") [ -n "$batch" ] || exit 0  # outside a batch, a blank line ends the commands
            batch=; echo ;;
    esac
done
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

    def like_https(self):
        """Put the remote behind HELPER: a plain path is sent by the commit the gate read, whatever is asked."""
        helper = self.folder / "bin" / "git-remote-relay"
        helper.parent.mkdir()
        helper.write_text(HELPER, encoding="utf-8", newline="\n")
        helper.chmod(0o755)
        self.enterContext(mock.patch.dict(os.environ, PATH=f"{helper.parent}{os.pathsep}{os.environ['PATH']}"))
        self.git("remote", "set-url", "origin", f"relay::{(self.folder / 'remote.git').as_posix()}")

    def push_and_commit_during_the_gate(self, *argv) -> str:
        """Start a push, commit while its gate runs, let it end; return the commit the gate read."""
        checked = self.git("rev-parse", "HEAD")
        (self.folder / "hold").write_text("", encoding="utf-8")
        self.assertEqual(self.call(*argv), 0, self.output)
        deadline = time.monotonic() + 60
        while "gate: running" not in self.text(".log"):
            self.assertLess(time.monotonic(), deadline, "the gate did not start")
            time.sleep(0.1)
        self.git("commit", "-q", "--allow-empty", "-m", "during the gate")
        (self.folder / "hold").unlink()
        self.assertEqual(self.finish(), 0, self.text(".log"))
        return checked

    def test_a_commit_made_during_the_gate_stays_local_and_the_last_line_says_so(self):
        self.like_https()
        checked = self.push_and_commit_during_the_gate()
        self.assertEqual(self.pushed(), checked)
        newer = self.git("rev-parse", "HEAD")[:8]
        for text in (self.output, self.text(".log")):
            last = text.strip().splitlines()[-1]
            self.assertIn("stays local", last)
            self.assertIn(newer, last)
        self.assertEqual(self.git("rev-parse", "--abbrev-ref", "work@{upstream}"), "origin/work")

    def test_a_push_with_nothing_committed_meanwhile_says_nothing_of_it(self):
        self.assertEqual(self.call(), 0, self.output)
        self.assertEqual(self.finish(), 0, self.output)
        self.assertNotIn("stays local", self.output + self.text(".log"))
        self.assertEqual(self.git("rev-parse", "--abbrev-ref", "work@{upstream}"), "origin/work")

    def test_named_refspecs_are_pinned_too(self):
        self.like_https()
        for argv, ref in ((("origin", "work"), "work"), (("origin", "HEAD"), "work"), (("origin",), "work"),
                          (("-f", "origin", "+HEAD:refs/heads/other"), "other"), (("origin", "work:refs/heads/full"), "full")):
            with self.subTest(argv=argv):
                checked = self.push_and_commit_during_the_gate("--", *argv)
                self.assertEqual(self.git("ls-remote", "origin", f"refs/heads/{ref}").split("\t")[0], checked)
        self.assertEqual(self.git("for-each-ref", "--format=%(upstream)", "refs/heads/work"), "")  # no -u asked

    def test_what_can_only_be_pushed_by_name_is_refused(self):
        for argv in (("--all", "origin"), ("--mirror", "origin"), ("origin", "refs/heads/*:refs/heads/*"), ("origin", ":")):
            self.assertEqual(self.call("--", *argv), 2, argv)
        self.assertIsNone(self.record())

    def test_a_destination_git_would_have_to_look_up_is_refused(self):
        # git expands these against the remote's refs: HEAD:v1 updates a remote tag v1, not a branch
        for spec in ("HEAD:v1", "work:heads/foo", "+HEAD:other"):
            self.assertEqual(self.call("--", "origin", spec), 2, spec)
            self.assertIn("in full", self.output.strip().splitlines()[-1])
        self.assertIsNone(self.record())

    def test_the_remote_of_the_repo_option_is_the_one_pushed_to(self):
        other = self.folder / "other.git"
        self.git("init", "-q", "--bare", str(other))
        self.git("remote", "add", "other", str(other))
        for argv in (("--repo=other",), ("--repo", "other")):
            with self.subTest(argv=argv):
                self.git("commit", "-q", "--allow-empty", "-m", argv[0])
                self.assertEqual(self.call("--", *argv), 0, self.output)
                self.assertEqual(self.finish(), 0, self.text(".log"))
                self.assertEqual(self.git("ls-remote", "other", "refs/heads/work").split("\t")[0],
                                 self.git("rev-parse", "HEAD"))
                self.assertEqual(self.pushed(), "")

    def test_a_deletion_and_a_tag_are_passed_on(self):
        self.git("tag", "-a", "v1", "-m", "v1")
        for argv in (("origin", "work", "work:refs/heads/gone", "v1"), ("origin", ":gone"), ("--delete", "origin", "work")):
            self.assertEqual(self.call("--", *argv), 0, self.output)
            self.assertEqual(self.finish(), 0, self.text(".log"))
        self.assertEqual(self.git("ls-remote", "--heads", "origin"), "")
        self.assertIn(self.git("rev-parse", "v1") + "\trefs/tags/v1", self.git("ls-remote", "origin"))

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
