"""Tests for pd2rx/tools/ci_local.py and pd2rx/hooks/pre-push. Run: python -m unittest discover -s pd2rx/tests"""

import contextlib
import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
import types
import unittest
from unittest import mock
from pathlib import Path

import yaml

import git_fixture

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import ci_local  # noqa: E402


def path(*parts: str) -> str:
    """A repo path built from parts: the layout ratchet reads a quoted path literal as a reference to a real file."""
    return "/".join(parts)


def workflow_steps() -> list[dict]:
    workflow = yaml.safe_load((ROOT / ci_local.WORKFLOW).read_text(encoding="utf-8"))
    return workflow["jobs"]["ci"]["steps"]


COMMAND = re.compile(r"""(?<!["\w/.-])\b(?:python|ruff|powershell)\b[^;}\n]*""")


def unnamed_run_steps(steps: list[dict]) -> list[dict]:
    """Steps that have no `name` and are not a `uses:` step: ci_local cannot match them by name."""
    return [s for s in steps if "name" not in s and "uses" not in s]


def stray_commands(run: str, markers: tuple) -> list[str]:
    """The command invocations in a step's `run` that none of the step's markers starts."""
    return [c.strip() for c in COMMAND.findall(run) if not any(c.strip().startswith(m) for m in markers)]


class StepsMatchWorkflow(unittest.TestCase):
    """ci_local.py's steps and pd2rx-ci.yml's `ci` job steps cannot drift apart."""

    def named(self) -> list[dict]:
        return [s for s in workflow_steps() if "name" in s]

    @staticmethod
    def gate_names(steps: list[dict]) -> list[str]:
        return [s["name"] for s in steps if s["name"] not in ci_local.SETUP_STEPS]

    def test_every_workflow_step_is_a_setup_step_or_a_gate_step_in_order(self):
        names = self.gate_names(self.named())
        self.assertEqual(names, [s.name for s in ci_local.STEPS],
                         "pd2rx-ci.yml's ci job and ci_local.STEPS differ: add, remove or reorder the step in both")

    def test_setup_steps_are_all_in_the_workflow(self):
        names = {s["name"] for s in self.named()}
        self.assertEqual(set(ci_local.SETUP_STEPS) - names, set())

    def test_each_command_is_in_its_workflow_step(self):
        runs = {s["name"]: s.get("run", "") for s in self.named()}
        for step in ci_local.STEPS:
            for marker in step.markers:
                self.assertIn(marker, runs[step.name], f"{step.name}: the workflow no longer runs `{marker}`")

    def test_every_unnamed_workflow_step_is_a_uses_step(self):
        self.assertEqual(unnamed_run_steps(workflow_steps()), [])

    def test_every_command_in_a_workflow_step_is_one_of_its_markers(self):
        runs = {s["name"]: s.get("run", "") for s in self.named()}
        for step in ci_local.STEPS:
            self.assertEqual(stray_commands(runs[step.name], step.markers), [], f"{step.name}: the workflow runs a command ci_local lacks")

    def test_an_unnamed_run_step_is_detected(self):
        self.assertEqual(len(unnamed_run_steps(workflow_steps() + [{"run": "python x.py"}])), 1)

    def test_an_extra_command_in_an_existing_step_is_detected(self):
        runs = {s["name"]: s.get("run", "") for s in self.named()}
        step = next(s for s in ci_local.STEPS if s.name == "Ruff")
        extra = "python " + path("tools", "extra.py")
        self.assertEqual(stray_commands(runs["Ruff"] + "\n" + extra + "\n", step.markers), [extra])

    def test_each_marker_is_one_of_the_commands(self):
        for step in ci_local.STEPS:
            self.assertEqual(len(step.markers), len(step.commands), step.name)
            for marker, argv in zip(step.markers, step.commands):
                self.assertEqual(marker.split()[0], argv[0], step.name)

    def test_a_step_only_the_workflow_has_is_detected(self):
        self.assertNotEqual(self.gate_names(self.named() + [{"name": "Something new"}]), [s.name for s in ci_local.STEPS])

    def test_a_step_only_ci_local_has_is_detected(self):
        self.assertNotEqual(self.gate_names(self.named()[:-1]), [s.name for s in ci_local.STEPS])

    def test_a_reordered_step_is_detected(self):
        steps = self.named()
        steps[-2], steps[-1] = steps[-1], steps[-2]
        self.assertNotEqual(self.gate_names(steps), [s.name for s in ci_local.STEPS])

    def test_ruff_pin_is_read_from_the_workflow(self):
        self.assertRegex(ci_local.workflow_pin("ruff") or "", r"^\d+\.\d+\.\d+$")

    def test_plugin_step_is_the_only_conditional_one(self):
        self.assertEqual([s.name for s in ci_local.STEPS if s.plugin], ["Plugin build and tests"])


class PluginSelection(unittest.TestCase):
    def test_plugin_change_selects_the_build(self):
        self.assertTrue(ci_local.plugin_needed(["pd2rx/README.md", path("plugin", "core-rules", "x.cpp")]))

    def test_toolkit_pin_selects_the_build(self):
        self.assertTrue(ci_local.plugin_needed(["toolkit.version"]))

    def test_other_changes_skip_the_build(self):
        self.assertFalse(ci_local.plugin_needed(["pd2rx/tools/ci_local.py", path("tools", "x.py"), path("files", "data", "a.txt"), "plugins.txt"]))

    def test_full_selects_it_always(self):
        self.assertTrue(ci_local.plugin_needed([], full=True))


class GitHookEnvironment(unittest.TestCase):
    def test_variables_that_name_the_pushed_repository_are_removed(self):
        env = {"GIT_DIR": ".", "GIT_INDEX_FILE": "x", "GIT_PREFIX": "", "PATH": "p", "GIT_EXEC_PATH": "e"}
        ci_local.scrub_git_env(env)
        self.assertEqual(env, {"PATH": "p", "GIT_EXEC_PATH": "e"})


class RunSteps(unittest.TestCase):
    def runner(self, failing=None):
        self.calls = []

        def run(argv, **kwargs):
            self.calls.append(argv)
            code = 1 if failing and failing in " ".join(argv) else 0
            return types.SimpleNamespace(returncode=code, stdout="boom output", stderr="")
        return run

    def steps(self):
        S = ci_local.Step
        return (S("One", (("python", "a"),), ("python a",)), S("Two", (("python", "b"), ("ruff", "c")), ("python b", "ruff c")),
                S("Three", (("python", "d"),), ("python d",)), S("Plug", (("python", "p"),), ("python p",), plugin=True))

    def run_all(self, failing=None, plugin=False):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            result = ci_local.run_steps(self.steps(), ROOT, {}, {"python": "PY", "ruff": "RUFF"}, plugin, self.runner(failing))
        self.output = out.getvalue()
        return result

    def test_runs_every_step_in_order_and_skips_the_plugin_step(self):
        self.assertEqual(self.run_all(), (True, ""))
        self.assertEqual([c[0:2] for c in self.calls], [["PY", "a"], ["PY", "b"], ["RUFF", "c"], ["PY", "d"]])

    def test_plugin_step_runs_when_selected(self):
        self.run_all(plugin=True)
        self.assertEqual(self.calls[-1], ["PY", "p"])

    def test_first_failure_stops_the_run_and_names_the_step(self):
        ok, name = self.run_all(failing="RUFF")
        self.assertEqual((ok, name), (False, "Two"))
        self.assertNotIn(["PY", "d"], self.calls)

    def test_failure_output_names_the_step_and_shows_its_output(self):
        self.run_all(failing="PY b")
        self.assertIn("FAIL Two", self.output)
        self.assertIn("boom output", self.output)

    def test_only_unittest_children_get_an_isolated_git_environment(self):
        caller = {
            "GIT_CONFIG_COUNT": "1",
            "GIT_CONFIG_KEY_0": "credential.helper",
            "GIT_CONFIG_VALUE_0": "",
            "GIT_SSH_COMMAND": "configured-ssh",
        }
        snapshot = dict(caller)
        calls = []

        def runner(argv, *, env, **kwargs):
            calls.append((argv, dict(env)))
            return types.SimpleNamespace(returncode=0)

        with contextlib.redirect_stdout(io.StringIO()):
            ok, _ = ci_local.run_steps(ci_local.STEPS, ROOT, caller, {"python": "PY"}, True, runner)

        self.assertTrue(ok)
        self.assertEqual(caller, snapshot)
        self.assertEqual([argv[-1] for argv, _ in calls], [
            "tools/tests", ".", "pd2rx/tests", "pd2rx/tools/check_customizations.py", "origin/main", "-Tests",
        ])
        self.assertEqual([env for _, env in calls], [
            {"GIT_SSH_COMMAND": "configured-ssh"}, snapshot,
            {"GIT_SSH_COMMAND": "configured-ssh"}, snapshot, snapshot, snapshot,
        ])


class SingleGate(unittest.TestCase):
    """One gate run per machine (BRODIABLO/Diablo#965): a second run is refused with the holder named, not left to compete."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.lock = Path(self.tmp.name) / "gate.lock"

    def test_the_lock_is_one_file_per_machine_whatever_temp_the_shell_sets(self):
        with mock.patch.dict(os.environ, {"TEMP": "a", "TMP": "a"}):
            first = ci_local.lock_path()
        with mock.patch.dict(os.environ, {"TEMP": "b", "TMP": "b"}):
            self.assertEqual(ci_local.lock_path(), first)
        with mock.patch.dict(os.environ, {"PD2RX_CI_LOCK": str(self.lock)}):
            self.assertEqual(ci_local.lock_path(), self.lock)

    def test_a_second_run_is_refused_and_names_the_first(self):
        with ci_local.single_gate(self.lock, "C:/lanes/856"):
            with self.assertRaises(ci_local.GateBusy) as busy, ci_local.single_gate(self.lock, "C:/lanes/965"):
                self.fail("the second run got the lock")
        self.assertIn(f"pid {os.getpid()}", str(busy.exception))
        self.assertIn("C:/lanes/856", str(busy.exception))
        self.assertIn("min ago", str(busy.exception))

    def test_the_lock_is_free_again_when_the_run_ends_or_fails(self):
        with ci_local.single_gate(self.lock, "one"):
            pass
        with self.assertRaises(RuntimeError), ci_local.single_gate(self.lock, "two"):
            raise RuntimeError("a step crashed")
        with ci_local.single_gate(self.lock, "three"):
            pass

    def test_a_lock_file_that_cannot_be_opened_does_not_refuse_the_push(self):
        blocker = Path(self.tmp.name) / "file"
        blocker.write_text("x", encoding="utf-8")
        ran = []
        with contextlib.redirect_stdout(io.StringIO()) as out, ci_local.single_gate(blocker / "gate.lock", "one"):
            ran.append(True)
        self.assertEqual(ran, [True])
        self.assertIn("running without it", out.getvalue())

    def main_with(self, gate_result=0):
        with mock.patch.dict(os.environ, {"PD2RX_CI_LOCK": str(self.lock)}), \
                mock.patch.object(ci_local, "gate", return_value=gate_result) as gate, \
                contextlib.redirect_stdout(io.TextIOWrapper(io.BytesIO(), encoding="utf-8")) as out:  # main() reconfigures it
            code = ci_local.main(["--head", "HEAD"])
            out.flush()
            return code, out.buffer.getvalue().decode("utf-8"), gate

    def test_main_runs_the_gate_when_the_lock_is_free(self):
        code, _, gate = self.main_with(0)
        self.assertEqual((code, gate.call_count), (0, 1))
        code, _, gate = self.main_with(1)  # a failing gate keeps its own exit code and frees the lock
        self.assertEqual((code, gate.call_count), (1, 1))

    def test_main_refuses_while_a_run_in_another_process_holds_the_lock(self):
        holder = subprocess.Popen(
            [sys.executable, "-c",
             "import os, sys\nfrom pathlib import Path\nsys.path.insert(0, sys.argv[1])\nimport ci_local\n"
             "with ci_local.single_gate(Path(sys.argv[2]), 'C:/lanes/856'):\n print('held', os.getpid(), flush=True)\n sys.stdin.read()",
             str(ROOT / "pd2rx" / "tools"), str(self.lock)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        try:
            held, pid = holder.stdout.readline().split()  # a venv launcher makes holder.pid the shim's
            self.assertEqual(held, "held")
            code, output, gate = self.main_with()
            self.assertEqual((code, gate.call_count), (ci_local.BUSY, 0))
            self.assertIn("FAIL Gate busy", output)
            self.assertIn(f"pid {pid}", output)
            self.assertIn("C:/lanes/856", output)
        finally:
            holder.stdin.close()
            holder.wait(timeout=30)
            holder.stdout.close()
        code, _, gate = self.main_with()  # the holder ended: the OS freed the lock
        self.assertEqual((code, gate.call_count), (0, 1))


class ChangedPaths(unittest.TestCase):
    def setUp(self):
        git_fixture.isolate_tool(self, ci_local)
        self.tmp = tempfile.TemporaryDirectory()
        self.repo = Path(self.tmp.name)
        self.git("init", "-q", "-b", "main")
        self.git("config", "user.email", "t@t")
        self.git("config", "user.name", "t")
        self.commit("base.txt")
        self.git("update-ref", "refs/remotes/origin/main", "HEAD")
        self.main = self.git("rev-parse", "HEAD")

    def tearDown(self):
        self.tmp.cleanup()

    def git(self, *args):
        return git_fixture.run(["git", "-C", str(self.repo), *args], capture_output=True, text=True, check=True).stdout.strip()

    def commit(self, path):
        f = self.repo / path
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(path, encoding="utf-8")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", path)
        return self.git("rev-parse", "HEAD")

    def test_new_branch_compares_with_origin_main(self):
        self.commit(path("plugin", "a.cpp"))
        head = self.commit("pd2rx/b.py")
        self.assertEqual(sorted(ci_local.changed_paths(self.repo, ci_local.ZEROS, head)), ["pd2rx/b.py", path("plugin", "a.cpp")])

    def test_existing_branch_compares_with_the_remote_commit(self):
        first = self.commit(path("plugin", "a.cpp"))
        head = self.commit("pd2rx/b.py")
        self.assertEqual(ci_local.changed_paths(self.repo, first, head), ["pd2rx/b.py"])

    def test_unknown_base_falls_back_to_origin_main(self):
        head = self.commit("pd2rx/b.py")
        self.assertEqual(ci_local.changed_paths(self.repo, "1" * 40, head), ["pd2rx/b.py"])


HOOK = ROOT / "pd2rx" / "hooks" / "pre-push"
SH = shutil.which("sh") or next((p for p in (r"C:\Program Files\Git\bin\sh.exe", r"C:\Program Files\Git\usr\bin\sh.exe") if Path(p).exists()), None)


@unittest.skipUnless(SH, "the pre-push hook is a POSIX sh script")
class PrePushHook(unittest.TestCase):
    """The hook with a fake interpreter that records the arguments ci_local.py would get."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        tmp = Path(self.tmp.name)
        self.log = tmp / "calls.log"
        self.fake = tmp / "fake.py"
        self.fake.write_text("import sys, os\nopen(os.environ['FAKE_LOG'], 'a').write(' '.join(sys.argv[1:]) + '\\n')\n"
                             "sys.exit(int(os.environ.get('FAKE_EXIT', '0')))\n", encoding="utf-8")
        # a sh script on every OS, as the hook runs $PYTHON from sh: a .cmd would make cmd.exe read the paths in its console
        # code page, which garbles a non-ASCII one (an accented user name) into "The system cannot find the path specified"
        self.cmd = tmp / "py"
        self.cmd.write_text(f'#!/bin/sh\nexec "{Path(sys.executable).as_posix()}" "{self.fake.as_posix()}" "$@"\n',
                            encoding="utf-8", newline="\n")
        self.cmd.chmod(0o755)

    def tearDown(self):
        self.tmp.cleanup()

    def push(self, lines, exit_code=0):
        env = git_fixture.sanitized_env(PYTHON=str(self.cmd), FAKE_LOG=str(self.log), FAKE_EXIT=str(exit_code))
        # stdin as bytes: git sends LF, and a text-mode pipe on Windows would send CRLF, leaving a CR on the remote sha
        result = git_fixture.run([SH, str(HOOK), "origin", "https://example.invalid/r.git"], input=lines.encode("utf-8"),
                                 capture_output=True, env=env, cwd=ROOT)
        result.stdout, result.stderr = (s.decode("utf-8", "replace") for s in (result.stdout, result.stderr))
        return result, (self.log.read_text().splitlines() if self.log.exists() else [])

    def test_pushed_branch_runs_ci_local_with_its_range(self):
        result, calls = self.push(f"refs/heads/t {'a' * 40} refs/heads/t {'b' * 40}\n")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(len(calls), 1)
        self.assertIn("ci_local.py --base " + "b" * 40 + " --head " + "a" * 40, calls[0])

    def test_failure_refuses_the_push(self):
        result, calls = self.push(f"refs/heads/t {'a' * 40} refs/heads/t {'b' * 40}\n", exit_code=1)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("refused", result.stderr)

    def test_busy_gate_refuses_the_push_and_says_why(self):
        result, calls = self.push(f"refs/heads/t {'a' * 40} refs/heads/t {'b' * 40}\n", exit_code=ci_local.BUSY)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("another pd2rx gate run is in progress", result.stderr)
        self.assertNotIn("a pd2rx-ci step fails", result.stderr)

    def test_deletion_is_not_checked(self):
        result, calls = self.push(f"(delete) {ci_local.ZEROS} refs/heads/t {'b' * 40}\n")
        self.assertEqual((result.returncode, calls), (0, []))

    def test_tag_is_not_checked(self):
        result, calls = self.push(f"refs/tags/v1 {'a' * 40} refs/tags/v1 {ci_local.ZEROS}\n")
        self.assertEqual((result.returncode, calls), (0, []))

    def test_head_pushed_as_a_branch_is_checked(self):
        result, calls = self.push(f"HEAD {'a' * 40} refs/heads/t {'b' * 40}\n")
        self.assertEqual((result.returncode, len(calls)), (0, 1), result.stderr)

    def test_new_branch_passes_zeros_as_the_base(self):
        result, calls = self.push(f"refs/heads/t {'a' * 40} refs/heads/t {ci_local.ZEROS}\n")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("--base " + ci_local.ZEROS, calls[0])


if __name__ == "__main__":
    unittest.main()
