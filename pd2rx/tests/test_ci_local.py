"""Tests for pd2rx/tools/ci_local.py and pd2rx/hooks/pre-push. Run: python -m unittest discover -s pd2rx/tests"""

import contextlib
import io
import os
import re
import shutil
import signal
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
import plugin_needed  # noqa: E402

# what the gates and the hook these tests start read here (pd2rx/tools/proofs.py)
CHILD_READS = ("pd2rx/hooks/pre-push", "pd2rx/tools/ci_local.py", "pd2rx/tools/plugin_needed.py")


def path(*parts: str) -> str:
    """A repo path built from parts: the layout ratchet reads a quoted path literal as a reference to a real file."""
    return "/".join(parts)


def workflow_jobs() -> dict[str, dict]:
    return yaml.safe_load((ROOT / ci_local.WORKFLOW).read_text(encoding="utf-8"))["jobs"]


def workflow_steps() -> list[dict]:
    """The steps of the jobs the `ci` job waits for, one job after the other."""
    jobs = workflow_jobs()
    return [step for name in jobs["ci"]["needs"] for step in jobs[name]["steps"]]


COMMAND = re.compile(r"""(?<!["\w/.-])\b(?:python|ruff|powershell)\b[^;}\n]*""")


def unnamed_run_steps(steps: list[dict]) -> list[dict]:
    """Steps that have no `name` and are not a `uses:` step: ci_local cannot match them by name."""
    return [s for s in steps if "name" not in s and "uses" not in s]


def stray_commands(run: str, markers: tuple) -> list[str]:
    """The command invocations in a step's `run` that none of the step's markers starts."""
    return [c.strip() for c in COMMAND.findall(run) if not any(c.strip().startswith(m) for m in markers)]


class StepsMatchWorkflow(unittest.TestCase):
    """ci_local.py's steps and the steps of pd2rx-ci.yml's check jobs cannot drift apart."""

    def named(self) -> list[dict]:
        return [s for s in workflow_steps() if "name" in s]

    @staticmethod
    def gate_names(steps: list[dict]) -> list[str]:
        return [s["name"] for s in steps if s["name"] not in ci_local.SETUP_STEPS]

    def test_every_workflow_step_is_a_setup_step_or_a_gate_step_in_order(self):
        names = self.gate_names(self.named())
        self.assertEqual(names, [s.name for s in ci_local.STEPS],
                         "pd2rx-ci.yml's check jobs and ci_local.STEPS differ: add, remove or reorder the step in both")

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
        steps = [s for s in self.named() if s["name"] != ci_local.STEPS[-1].name]
        self.assertNotEqual(self.gate_names(steps), [s.name for s in ci_local.STEPS])

    def test_a_reordered_step_is_detected(self):
        steps = [s for s in self.named() if s["name"] not in ci_local.SETUP_STEPS]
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
        self.assertFalse(ci_local.plugin_needed(["pd2rx/tools/ci_local.py", "pd2rx/README.md", path("docs", "x.md")]))

    def test_the_workflow_asks_the_same_rule_and_skips_only_on_a_plain_no(self):
        steps = {s.get("name"): s for s in workflow_steps()}
        self.assertIn("python pd2rx/tools/plugin_needed.py --base", steps["Plugin inputs"]["run"])
        self.assertEqual(steps["Plugin inputs"]["id"], "plugin")
        self.assertEqual(steps["Plugin part"]["if"], "steps.plugin.outputs.needed != 'false'")
        self.assertEqual(steps["Plugin part"]["id"], "part")
        self.assertEqual(steps["Plugin build and tests"]["if"],
                         "steps.plugin.outputs.needed != 'false' && steps.part.outputs.built != 'true'")
        self.assertEqual([name for name, s in steps.items() if name and "if" in s],
                         ["Wiki text", "Plugin part", "Plugin build and tests"])

    def test_the_plugin_machines_build_every_part(self):
        plugins = workflow_jobs()["plugins"]
        parts = plugins["strategy"]["matrix"]["part"]
        self.assertEqual(parts, [f"{n}/{len(parts)}" for n in range(1, len(parts) + 1)])
        part = next(s for s in plugins["steps"] if s.get("name") == "Plugin part")
        self.assertEqual(part["env"]["PART"], "${{ matrix.part }}")
        self.assertEqual(part["run"].count("affected_build.py --part $env:PART"), 2)

    def test_the_plugin_machines_leave_out_only_what_the_build_never_reads(self):
        lines = workflow_jobs()["plugins"]["steps"][0]["with"]["sparse-checkout"].split()
        self.assertEqual(lines[0], "/*")
        left_out = [line[2:] for line in lines if line.startswith("!/")]
        back = [line[1:] for line in lines[1:] if line.startswith("/")]
        for folder in left_out:
            with self.subTest(folder):
                self.assertIn(folder, plugin_needed.UNREAD)
                for read in plugin_needed.READ:
                    if read.startswith(folder):
                        self.assertTrue(read.startswith(tuple(back)), read)

    def test_ci_passes_only_when_every_check_job_did(self):
        """merge-on-green requires the `ci` check alone, and reads a skipped job as green."""
        jobs = workflow_jobs()
        ci = jobs["ci"]
        self.assertEqual(set(ci["needs"]), set(jobs) - {"ci", "fold-changelog"})
        self.assertEqual(ci["if"], f"always() && {jobs[ci['needs'][0]]['if']}")
        step, = ci["steps"]
        self.assertEqual(step["env"]["RESULTS"], "${{ join(needs.*.result, ' ') }}")
        self.assertIn(f'[ "$RESULTS" = "{" ".join(["success"] * len(ci["needs"]))}" ]', step["run"])

    def test_the_check_jobs_run_on_github_machines(self):
        """Never on our PC, where they wait for each other, the lanes and the games."""
        jobs = workflow_jobs()
        for name in jobs["ci"]["needs"]:
            self.assertEqual(jobs[name]["runs-on"], "windows-latest", name)
            self.assertNotIn("continue-on-error", jobs[name], name)

    def test_full_selects_it_always(self):
        self.assertTrue(ci_local.plugin_needed([], full=True))


class PluginTools(unittest.TestCase):
    def test_cmake_missing_from_path_is_a_problem_named_up_front(self):
        with tempfile.TemporaryDirectory() as empty:
            problems = ci_local.plugin_tool_problems({"PATH": empty})
        self.assertEqual(len(problems), 1)
        self.assertIn("cmake is not on PATH", problems[0])

    def test_cmake_on_path_is_no_problem(self):
        with tempfile.TemporaryDirectory() as folder:
            name = "cmake.exe" if os.name == "nt" else "cmake"
            exe = Path(folder) / name
            exe.write_text("", encoding="utf-8")
            exe.chmod(0o755)
            self.assertEqual(ci_local.plugin_tool_problems({"PATH": folder}), [])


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

    def test_only_the_plugin_step_takes_the_build_turn(self):
        inside = []

        @contextlib.contextmanager
        def turn():
            inside.append(len(self.calls))  # the commands run before the turn was asked for
            yield False
            inside.append(len(self.calls))
        with contextlib.redirect_stdout(io.StringIO()):
            ci_local.run_steps(self.steps(), ROOT, {}, {}, True, self.runner(), build_turn=turn)
        self.assertEqual(inside, [4, 5])

    def test_the_plugin_step_is_skipped_when_the_turn_says_the_tree_passed(self):
        @contextlib.contextmanager
        def turn():
            yield True
        with contextlib.redirect_stdout(io.StringIO()) as out:
            ok, _ = ci_local.run_steps(self.steps(), ROOT, {}, {"python": "PY"}, True, self.runner(), build_turn=turn)
        self.assertTrue(ok)
        self.assertNotIn(["PY", "p"], self.calls)
        self.assertIn("skip Plug: another run passed this tree", out.getvalue())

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
            "tools/tests", ".", "pd2rx/tests", "pd2rx/tools/check_customizations.py", "origin/main", "origin/main", "-Tests",
        ])
        self.assertEqual([env for _, env in calls], [
            {"GIT_SSH_COMMAND": "configured-ssh"}, snapshot,
            {"GIT_SSH_COMMAND": "configured-ssh"}, snapshot, snapshot, snapshot, snapshot,
        ])


class SingleGate(unittest.TestCase):
    """One plugin build per machine (BRODIABLO/Diablo#965): a second run is refused with the holder named, not left to compete."""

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
        def build(args, key):  # a gate whose range needs the plugin build
            with ci_local.build_turn(key):
                ran.append(True)
            return gate_result
        ran = []
        with mock.patch.dict(os.environ, {"PD2RX_CI_LOCK": str(self.lock), "PD2RX_CI_WAIT": "0"}), \
                mock.patch.object(ci_local, "gate", side_effect=build), \
                mock.patch.object(ci_local, "quick_checks", return_value=0), \
                mock.patch.object(ci_local, "pass_key", return_value=None), \
                contextlib.redirect_stdout(io.TextIOWrapper(io.BytesIO(), encoding="utf-8")) as out:  # main() reconfigures it
            code = ci_local.main(["--head", "HEAD"])
            out.flush()
            return code, out.buffer.getvalue().decode("utf-8"), len(ran)

    def test_main_runs_the_gate_when_the_lock_is_free(self):
        code, _, builds = self.main_with(0)
        self.assertEqual((code, builds), (0, 1))
        code, _, builds = self.main_with(1)  # a failing gate keeps its own exit code and frees the lock
        self.assertEqual((code, builds), (1, 1))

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
            code, output, builds = self.main_with()
            self.assertEqual((code, builds), (ci_local.BUSY, 0))
            self.assertIn("FAIL Gate busy", output)
            self.assertIn(f"pid {pid}", output)
            self.assertIn("C:/lanes/856", output)
        finally:
            holder.stdin.close()
            holder.wait(timeout=30)
            holder.stdout.close()
        code, _, builds = self.main_with()  # the holder ended: the OS freed the lock
        self.assertEqual((code, builds), (0, 1))


# A real process for the queue tests: argv is the tools folder, the lock, a name, the wait limit and the order log.
CONTENDER = """
import os, sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
import ci_local
ci_local.POLL_SECONDS = 0.05
try:
    with ci_local.single_gate(Path(sys.argv[2]), "C:/lanes/" + sys.argv[3], float(sys.argv[4])):
        with open(sys.argv[5], "a") as log:
            log.write(sys.argv[3] + "\\n")
        print("held", os.getpid(), flush=True)
        sys.stdin.readline()
except ci_local.GateBusy as busy:
    print("busy", busy, flush=True)
"""

# The gate as older checkouts run it: it locks byte 0 of the same file, writes its owner line and takes no ticket.
OLD_GATE = """
import os, sys, time
with os.fdopen(os.open(sys.argv[1], os.O_RDWR | os.O_CREAT | getattr(os, "O_BINARY", 0)), "r+b") as f:
    if os.name == "nt":
        import msvcrt
        msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
    else:
        import fcntl
        fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
    f.seek(1)
    f.write(f"{os.getpid()}\\t{int(time.time())}\\tC:/lanes/old".encode())
    f.flush()
    print("held", os.getpid(), flush=True)
    sys.stdin.readline()
"""


class GateQueue(unittest.TestCase):
    """A busy gate is waited for in arrival order (BRODIABLO/Diablo#1569), shown with real processes on a temporary lock."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.lock = Path(self.tmp.name) / "gate.lock"
        self.log = Path(self.tmp.name) / "order.log"
        self.processes = []
        self.addCleanup(self.stop)

    def stop(self):
        for process, pid in self.processes:
            if process.poll() is None:
                self.kill((process, pid))
            process.stdin.close()
            process.stdout.close()

    def start(self, code, *args):
        process = subprocess.Popen([sys.executable, "-c", code, *args], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                   text=True)
        entry = [process, None]
        self.processes.append(entry)
        return entry

    def contender(self, name, wait=60):
        return self.start(CONTENDER, str(ROOT / "pd2rx" / "tools"), str(self.lock), name, str(wait), str(self.log))

    def line(self, entry, start):
        """The next output line that starts with `start`."""
        for text in entry[0].stdout:
            if text.startswith(start):
                if start == "held":
                    entry[1] = int(text.split()[1])  # a venv launcher makes Popen.pid the shim's
                return text.strip()
        self.fail(f"the process ended without a {start!r} line")

    def release(self, entry):
        entry[0].stdin.write("\n")
        entry[0].stdin.flush()
        entry[0].wait(timeout=30)

    def kill(self, entry):
        """End the Python process itself, with no chance to clean up."""
        if entry[1]:
            with contextlib.suppress(OSError):
                os.kill(entry[1], signal.SIGTERM)  # TerminateProcess on Windows
        else:
            entry[0].kill()
        entry[0].wait(timeout=30)

    def queued(self, name, wait=60):
        """A contender that is in the queue: it has said so, and its real pid is its ticket's."""
        entry = self.contender(name, wait)
        said = self.line(entry, "wait")
        newest = max((self.lock.parent / "gate.lock.queue").glob("*.ticket"))
        with open(newest, "rb") as f:
            f.seek(1)
            entry[1] = int(f.read().split(b"\t")[0])
        return entry, said

    def holder(self):
        entry = self.contender("first")
        self.line(entry, "held")
        return entry

    def order(self):
        return self.log.read_text().split()

    def test_waiters_get_the_gate_in_arrival_order_and_are_told_the_holder_and_the_count(self):
        first = self.holder()
        waiters = [self.queued(name) for name in ("a", "b", "c")]
        for ahead, (_, said) in enumerate(waiters):
            self.assertIn(f"held by pid {first[1]}, C:/lanes/first, since ", said)
            self.assertIn(f"; {ahead} queued ahead of this one", said)
        self.release(first)
        for entry, _ in waiters:
            self.line(entry, "held")
            self.release(entry)
        self.assertEqual(self.order(), ["first", "a", "b", "c"])
        self.assertEqual(list((self.lock.parent / "gate.lock.queue").glob("*.ticket")), [])

    def test_a_holder_that_dies_does_not_block_the_next_run(self):
        first = self.holder()
        waiter, _ = self.queued("a")
        self.kill(first)
        self.line(waiter, "held")
        self.release(waiter)

    def test_a_waiter_that_dies_does_not_block_those_behind_it(self):
        first = self.holder()
        dead, _ = self.queued("a")
        behind, _ = self.queued("b")
        self.kill(dead)
        self.assertIn("; 0 queued ahead", self.line(behind, "wait"))
        self.release(first)
        self.line(behind, "held")
        self.release(behind)
        self.assertEqual(self.order(), ["first", "b"])

    def test_a_dead_waiter_at_the_head_of_a_free_gate_is_removed(self):
        first = self.holder()
        dead, _ = self.queued("a")
        self.kill(dead)
        self.release(first)
        late = self.contender("late")
        self.line(late, "held")
        self.release(late)

    def test_the_wait_has_a_limit(self):
        first = self.holder()
        self.queued("a")
        limited = self.contender("b", wait=1)
        busy = self.line(limited, "busy")
        self.assertIn(f"held by pid {first[1]}, C:/lanes/first", busy)
        self.assertIn("1 queued ahead", busy)
        limited[0].wait(timeout=30)
        self.assertEqual(len(list((self.lock.parent / "gate.lock.queue").glob("*.ticket"))), 1)

    def test_an_older_gate_that_holds_the_lock_is_waited_for(self):
        old = self.start(OLD_GATE, str(self.lock))
        self.line(old, "held")
        waiter, said = self.queued("a")
        self.assertIn(f"held by pid {old[1]}, C:/lanes/old", said)
        self.release(old)
        self.line(waiter, "held")
        self.release(waiter)

    def test_the_limit_comes_from_the_environment(self):
        with mock.patch.dict(os.environ, {"PD2RX_CI_WAIT": "7"}):
            self.assertEqual(ci_local.wait_limit(), 7.0)
        with mock.patch.dict(os.environ, {"PD2RX_CI_WAIT": ""}):
            self.assertEqual(ci_local.wait_limit(), ci_local.WAIT_SECONDS)


class ChangedPaths(unittest.TestCase):
    def setUp(self):
        git_fixture.isolate_tool(self, ci_local)
        self.tmp = tempfile.TemporaryDirectory()
        home = Path(self.tmp.name)
        git_fixture.seeded("changed_paths", self.start, home)
        self.repo = home

    def start(self, folder):
        self.repo = folder
        self.git("init", "-q", "-b", "main")
        self.git("config", "user.email", "t@t")
        self.git("config", "user.name", "t")
        self.commit("base.txt")
        self.git("update-ref", "refs/remotes/origin/main", "HEAD")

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


class PushedCommitFixture(unittest.TestCase):
    """A fixture repository stands in for pd2rX, one step for its steps."""

    def setUp(self):
        git_fixture.isolate_tool(self, ci_local)
        self.tmp = tempfile.TemporaryDirectory()
        self.parent = Path(self.tmp.name) / "gates"
        home = Path(self.tmp.name) / "repo"
        self.head = git_fixture.seeded("pushed_commit", self.start, home)
        self.repo = home
        step = ci_local.Step("Marker", (("python", "check.py"),), ("python check.py",))
        self.trees = []
        self.during_first_run = None  # an edit a test makes while the first run is going

        def prepare(tree, home):
            self.trees.append((tree, home))
            if len(self.trees) == 1 and self.during_first_run:
                self.during_first_run()
            return dict(os.environ), {"python": sys.executable}, []
        for name, value in (("REPO", self.repo), ("STEPS", (step,)), ("prepare_environment", prepare),
                            ("plugin_tool_problems", lambda env: []),
                            ("ascii_temp", lambda env, repo: self.parent)):
            self.enterContext(mock.patch.object(ci_local, name, value))

    def start(self, folder):
        self.repo = folder
        self.git("init", "-q", "-b", "main")
        self.git("config", "user.email", "t@t")
        self.git("config", "user.name", "t")
        (self.repo / "check.py").write_text("import sys\nsys.exit(open('marker.txt').read().strip() != 'good')\n",
                                            encoding="utf-8")
        head = self.commit("good")
        self.git("update-ref", "refs/remotes/origin/main", "HEAD")
        return head

    def tearDown(self):
        self.tmp.cleanup()

    def git(self, *args):
        return git_fixture.run(["git", "-C", str(self.repo), *args], capture_output=True, text=True, check=True).stdout.strip()

    def commit(self, marker):
        self.mark(marker)
        self.git("add", "-A")
        self.git("commit", "-q", "-m", marker)
        return self.git("rev-parse", "HEAD")

    def mark(self, marker):
        (self.repo / "marker.txt").write_text(marker, encoding="utf-8")

    def gate(self, head):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            code = ci_local.gate(types.SimpleNamespace(head=head, base=None, full=False))
        self.output = out.getvalue()
        return code

    def ran_in(self):
        """Where each run went: "repo" for the pushing checkout, "checkout" for a temporary one."""
        return ["repo" if tree == self.repo else "checkout" if tree.parent == self.parent and home == self.repo else tree
                for tree, home in self.trees]

    def worktrees(self):
        return len(self.git("worktree", "list", "--porcelain").split("\n\n"))


class PushedCommit(PushedCommitFixture):
    """gate() tests the pushed commit, so the pushing checkout's uncommitted edits can neither fail nor pass it
    (BRODIABLO/Diablo#1156): in place when the checkout is clean at that commit and stays so for the run, else on a
    temporary checkout."""

    # the two acceptance cases
    def test_a_dirty_invalid_edit_does_not_fail_a_clean_commit(self):
        self.mark("bad")
        self.assertEqual(self.gate(self.head), 0, self.output)
        self.assertEqual(self.ran_in(), ["checkout"])

    def test_an_invalid_commit_fails_with_a_clean_tree(self):
        head = self.commit("bad")
        self.assertEqual(self.git("status", "--porcelain"), "")
        self.assertEqual(self.gate(head), 1)
        self.assertIn("FAIL Marker", self.output)

    def test_a_dirty_valid_edit_does_not_pass_an_invalid_commit(self):
        head = self.commit("bad")
        self.mark("good")
        self.assertEqual(self.gate(head), 1)

    # the paths
    def test_a_clean_checkout_at_the_pushed_commit_runs_in_place(self):
        self.assertEqual(self.gate(self.head), 0, self.output)
        self.assertEqual(self.ran_in(), ["repo"])
        self.assertEqual(list(self.parent.glob("*")), [])

    def test_a_checkout_at_another_commit_runs_on_a_checkout_of_the_pushed_one(self):
        bad = self.commit("bad")
        self.git("checkout", "-q", "--detach", self.head)
        self.assertEqual(self.gate(bad), 1)
        self.assertEqual(self.ran_in(), ["checkout"])

    def test_an_edit_during_an_in_place_run_voids_it_and_reruns_on_a_checkout(self):
        self.during_first_run = lambda: self.mark("bad")  # the #1116 case: the run would fail on an edit made during it
        self.assertEqual(self.gate(self.head), 0, self.output)
        self.assertEqual(self.ran_in(), ["repo", "checkout"])
        self.assertIn("changed during the run", self.output)

    def test_an_edit_during_an_in_place_run_cannot_pass_an_invalid_commit(self):
        head = self.commit("bad")
        self.during_first_run = lambda: self.mark("good")
        self.assertEqual(self.gate(head), 1)
        self.assertEqual(self.ran_in(), ["repo", "checkout"])

    def test_a_commit_during_an_in_place_run_voids_it(self):
        def commit_more():
            (self.repo / "other.txt").write_text("x", encoding="utf-8")
            self.git("add", "-A")
            self.git("commit", "-q", "-m", "more")
        self.during_first_run = commit_more
        self.gate(self.head)
        self.assertEqual(self.ran_in(), ["repo", "checkout"])

    def test_without_head_the_working_tree_is_tested(self):
        self.mark("bad")
        self.assertEqual(self.gate(None), 1)
        self.assertEqual(self.ran_in(), ["repo"])

    # the temporary checkout
    def test_the_temporary_checkout_is_removed(self):
        self.mark("bad")
        self.gate(self.head)
        self.assertFalse(self.trees[0][0].exists())
        self.assertEqual(self.worktrees(), 1)

    def test_the_temporary_checkout_is_removed_when_a_step_raises(self):
        with self.assertRaises(KeyboardInterrupt):
            with ci_local.commit_checkout(self.repo, self.head, self.parent) as tree:
                raise KeyboardInterrupt
        self.assertFalse(tree.exists())
        self.assertEqual(self.worktrees(), 1)

    def test_a_killed_run_s_leftover_is_removed_by_the_next_checkout(self):
        leftover = self.parent / "pd2rx-run-killed"
        (leftover / "files").mkdir(parents=True)
        leftover.with_name(leftover.name + ci_local.LIVE_SUFFIX).write_text("", encoding="utf-8")  # nobody locks it
        old = self.parent / "pd2rx-run-old"  # no lock file: its age decides
        old.mkdir()
        os.utime(old, (0, 0))
        self.mark("bad")
        self.assertEqual(self.gate(self.head), 0, self.output)
        self.assertEqual(list(self.parent.iterdir()), [])

    def test_a_running_checkout_survives_another_run_s_cleanup(self):
        with ci_local.commit_checkout(self.repo, self.head, self.parent) as first:
            os.utime(first, (0, 0))  # old enough that only its lock protects it
            with ci_local.commit_checkout(self.repo, self.head, self.parent) as second:
                self.assertTrue((first / "marker.txt").is_file())
                self.assertNotEqual(first, second)
        self.assertEqual((list(self.parent.iterdir()), self.worktrees()), ([], 1))

    def test_an_unknown_commit_fails_the_checkout(self):
        self.enterContext(mock.patch.object(ci_local, "changed_paths", return_value=[]))  # the range step fails it first
        self.assertEqual(self.gate("1" * 40), 1)
        self.assertIn("FAIL Checkout of", self.output)
        self.assertEqual((list(self.parent.iterdir()), self.worktrees()), ([], 1))


class PassRecord(PushedCommitFixture):
    """A push whose tree already passed every step skips them; any content change runs them again."""

    def setUp(self):
        super().setUp()
        self.enterContext(mock.patch.dict(os.environ, {"PD2RX_CI_LOCK": str(Path(self.tmp.name) / "gate.lock")}))
        self.git("checkout", "-q", "-b", "work")
        self.enterContext(mock.patch.object(ci_local, "quick_checks", return_value=0))

    def push(self, head, base=None, full=False):
        """main() as the hook calls it; how many times the steps ran."""
        before = len(self.trees)
        argv = ["--head", head] + (["--base", base] if base else []) + (["--full"] if full else [])
        with contextlib.redirect_stdout(io.TextIOWrapper(io.BytesIO(), encoding="utf-8")) as out:  # main() reconfigures it
            code = ci_local.main(argv)
            out.flush()
            self.output = out.buffer.getvalue().decode("utf-8")
        return code, len(self.trees) - before

    def test_a_pass_then_a_push_of_the_same_tree_skips(self):
        head = self.head
        self.assertEqual(self.push(head), (0, 1), self.output)
        self.assertEqual(self.push(head), (0, 0))
        self.assertIn(f"pre-push: tree {self.git('rev-parse', head + '^{tree}')[:12]} already passed, skipping", self.output)

    def test_an_amend_that_keeps_the_tree_skips(self):
        (self.repo / "other.txt").write_text("x", encoding="utf-8")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "more")
        head = self.git("rev-parse", "HEAD")
        self.push(head)
        self.git("commit", "-q", "--amend", "-m", "reworded")
        amended = self.git("rev-parse", "HEAD")
        self.assertNotEqual(amended, head)
        self.assertEqual(self.push(amended), (0, 0))

    def test_the_record_is_shared_by_every_worktree(self):
        head = self.head
        self.push(head)
        other = Path(self.tmp.name) / "other"
        self.git("worktree", "add", "-q", "--detach", str(other), head)
        self.enterContext(mock.patch.object(ci_local, "REPO", other))
        self.assertEqual(self.push(head), (0, 0))

    def test_a_content_change_runs_every_step(self):
        self.push(self.head)
        (self.repo / "other.txt").write_text("x", encoding="utf-8")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "more")
        self.assertEqual(self.push(self.git("rev-parse", "HEAD")), (0, 1))

    def test_a_failed_run_records_nothing(self):
        bad = self.commit("bad")
        self.assertEqual(self.push(bad), (1, 1))
        self.assertEqual(self.push(bad), (1, 1))
        self.assertFalse((Path(self.git("rev-parse", "--path-format=absolute", "--git-common-dir")) / ci_local.PASSES_NAME).exists())

    def test_an_interrupted_run_records_nothing(self):
        head = self.head
        with mock.patch.object(ci_local, "run_in", side_effect=KeyboardInterrupt), self.assertRaises(KeyboardInterrupt):
            self.push(head)
        self.assertEqual(self.push(head), (0, 1))

    def test_a_rerun_after_an_edit_during_the_run_records_only_its_real_result(self):
        head = self.commit("bad")
        self.during_first_run = lambda: self.mark("good")  # the in-place run passes on the edit; the rerun fails
        self.assertEqual(self.push(head), (1, 2))
        self.git("checkout", "-q", "--", ".")
        self.during_first_run = None
        self.trees.clear()
        self.assertEqual(self.push(head), (1, 1))

    def test_a_pass_without_the_plugin_step_does_not_cover_a_push_that_needs_it(self):
        head = self.head
        self.push(head)
        self.assertEqual(self.push(head, full=True), (0, 1))
        self.assertEqual(self.push(head, full=True), (0, 0))
        self.assertEqual(self.push(head), (0, 0))  # a pass with the plugin step covers one without it

    def test_a_change_to_the_gate_voids_the_record(self):
        head = self.head
        self.push(head)
        self.enterContext(mock.patch.object(ci_local, "gate_version", return_value="changed"))
        self.assertEqual(self.push(head), (0, 1))

    def test_the_record_keeps_only_the_newest_passes(self):
        self.enterContext(mock.patch.object(ci_local, "PASSES_KEPT", 2))
        for n in range(3):
            ci_local.record_pass(self.repo, (f"tree{n}", "0", "v"))
        self.assertEqual(ci_local.passed_keys(self.repo), {("tree1", "0", "v"), ("tree2", "0", "v")})


class QuickChecks(PushedCommitFixture):
    """The checks that take seconds run on the pushed commit before the run joins the queue (BRODIABLO/Diablo#1569)."""

    def setUp(self):
        super().setUp()
        self.lock = Path(self.tmp.name) / "gate.lock"
        self.enterContext(mock.patch.dict(os.environ, {"PD2RX_CI_LOCK": str(self.lock), "PD2RX_CI_WAIT": "0"}))
        quick = ci_local.Step("Quick", (("python", "check.py"),), ())
        self.enterContext(mock.patch.object(ci_local, "QUICK_STEPS", (quick,)))

    def push(self, head, *flags):
        with contextlib.redirect_stdout(io.TextIOWrapper(io.BytesIO(), encoding="utf-8")) as out:  # main() reconfigures it
            code = ci_local.main(["--head", head, *flags])
            out.flush()
            self.output = out.buffer.getvalue().decode("utf-8")
        return code

    def test_a_failing_quick_check_refuses_before_the_lock_is_asked_for(self):
        bad = self.commit("bad")
        with ci_local.single_gate(self.lock, "another run"):
            self.assertEqual(self.push(bad), 1)
        self.assertIn("FAIL Quick", self.output)
        self.assertNotIn("Gate busy", self.output)

    def test_they_test_the_pushed_commit_not_the_working_tree(self):
        bad = self.commit("bad")
        self.mark("good")
        self.assertEqual(self.push(bad), 1)
        self.assertIn("FAIL Quick", self.output)
        self.assertEqual(list(self.parent.glob("*")), [])

    def test_passing_quick_checks_go_on_to_the_full_steps(self):
        self.assertEqual(self.push(self.head), 0, self.output)
        self.assertLess(self.output.index("ok   Quick"), self.output.index("ok   Marker"))

    def test_their_checkout_leaves_the_gate_s_and_a_recent_one_alone(self):
        for name in ("pd2rx-run-running", "pd2rx-quick-running"):
            (self.parent / name).mkdir(parents=True)
        with ci_local.commit_checkout(self.repo, self.head, self.parent, ci_local.QUICK_CHECKOUT):
            pass
        self.assertEqual(sorted(p.name for p in self.parent.iterdir()), ["pd2rx-quick-running", "pd2rx-run-running"])

    def test_a_range_without_a_plugin_change_does_not_wait_for_a_build(self):
        with ci_local.single_gate(self.lock, "another lane's plugin build"):
            self.assertEqual(self.push(self.head), 0, self.output)
        self.assertIn("ok   Marker", self.output)
        self.assertNotIn("Gate busy", self.output)

    def plugin_steps(self):
        check = (("python", "check.py"),)
        return (ci_local.Step("Marker", check, ()), ci_local.Step("Build", check, (), plugin=True))

    def test_a_plugin_push_runs_its_other_steps_and_waits_for_the_build(self):
        (self.repo / "toolkit.version").write_text("x", encoding="utf-8")
        head = self.commit("good")
        with mock.patch.object(ci_local, "STEPS", self.plugin_steps()), \
                ci_local.single_gate(self.lock, "another lane's plugin build"):
            self.assertEqual(self.push(head), ci_local.BUSY, self.output)
        self.assertLess(self.output.index("ok   Marker"), self.output.index("FAIL Gate busy"))
        self.assertNotIn("ok   Build", self.output)
        self.assertEqual(ci_local.passed_keys(self.repo), set())

    def test_a_tree_another_run_passed_during_the_wait_is_not_built_again(self):
        (self.repo / "toolkit.version").write_text("x", encoding="utf-8")
        head = self.commit("good")
        key = ci_local.pass_key(self.repo, types.SimpleNamespace(head=head, base=None, full=False))

        @contextlib.contextmanager
        def waited(*args):
            ci_local.record_pass(self.repo, key)
            yield
        with mock.patch.object(ci_local, "STEPS", self.plugin_steps()), mock.patch.object(ci_local, "single_gate", waited):
            self.assertEqual(self.push(head), 0, self.output)
        self.assertIn("skip Build: another run passed", self.output)

    def branch_steps(self):
        """Stand-ins for the full steps, and for a branch push's with --quick."""
        branch = (ci_local.Step("Branch", (("python", "check.py"),), ()),)
        self.enterContext(mock.patch.object(ci_local, "STEPS", self.plugin_steps()))
        self.enterContext(mock.patch.object(ci_local, "BRANCH_STEPS", branch))

    def test_a_branch_push_of_a_plugin_change_runs_only_its_steps_and_never_waits(self):
        self.branch_steps()
        (self.repo / "toolkit.version").write_text("x", encoding="utf-8")
        head = self.commit("good")
        with ci_local.single_gate(self.lock, "another lane's plugin build"):
            self.assertEqual(self.push(head, "--quick"), 0, self.output)
        self.assertEqual(re.findall(r"^ok   (\w+)", self.output, re.M), ["Branch"])
        self.assertNotIn("Gate busy", self.output)

    def test_a_failing_branch_push_is_refused(self):
        self.branch_steps()
        self.assertEqual(self.push(self.commit("bad"), "--quick"), 1)
        self.assertIn("FAIL Branch", self.output)

    def test_a_quick_pass_does_not_count_for_a_push_of_the_same_tree_to_main(self):
        self.branch_steps()
        self.assertEqual(self.push(self.head, "--quick"), 0, self.output)
        self.assertEqual(ci_local.passed_keys(self.repo), set())
        self.assertEqual(self.push(self.head), 0, self.output)
        self.assertIn("ok   Marker", self.output)
        self.assertNotIn("already passed", self.output)


class QuickStepList(unittest.TestCase):
    def test_a_branch_push_runs_the_quick_checks_ruff_and_the_wiki_check(self):
        self.assertEqual([s.name for s in ci_local.BRANCH_STEPS],
                         ["Layout", "Rule registry", "Player changelog", "Ruff", "Wiki"])

    def test_every_quick_check_exists_and_is_also_in_the_full_steps(self):
        full = [argv for step in ci_local.STEPS for argv in step.commands]
        for step in ci_local.BRANCH_STEPS:
            for argv in step.commands:
                if argv[1:3] == ("-m", "unittest"):
                    self.assertTrue((ROOT / argv[3]).is_file(), argv[3])
                    self.assertTrue(argv[3].startswith("tools/tests/test_"), "the Tool tests step must discover it")
                else:
                    self.assertIn(argv, full)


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

    def test_only_a_push_to_main_runs_the_full_gate(self):
        for remote, quick in (("main", False), ("ticket/1-x", True), ("x/main", True), ("main-x", True)):
            with self.subTest(remote):
                self.log.unlink(missing_ok=True)
                result, calls = self.push(f"refs/heads/main {'a' * 40} refs/heads/{remote} {'b' * 40}\n")
                self.assertEqual((result.returncode, len(calls)), (0, 1), result.stderr)
                self.assertEqual("--quick" in calls[0].split(), quick)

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
