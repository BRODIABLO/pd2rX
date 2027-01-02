"""Run the steps of `pd2rx-ci`'s check jobs locally, in the workflow's order (BRODIABLO/Diablo#869).

Usage:
    python pd2rx/tools/ci_local.py                       # the working tree, the branch against origin/main
    python pd2rx/tools/ci_local.py --full                # also build the plugins and run their tests
    python pd2rx/tools/ci_local.py --base <sha> --head <sha>   # a range pushed to main, as pd2rx/hooks/pre-push passes it
    python pd2rx/tools/ci_local.py --quick --base <sha> --head <sha>   # the same for any other branch

With --quick only BRANCH_STEPS run: the layout ratchet, the rule registry, the player changelog, ruff and the wiki check.
GitHub CI runs every step before a pull request merges, so a branch push does not repeat them; a push to main meets CI
only after the code is in, so it runs them all here. A --quick run never takes the build lock and records no pass.

With --head the gate tests that commit, so an uncommitted edit to the files the steps test, even one made during the
run, can neither fail nor pass a push (BRODIABLO/Diablo#1156). A clean checkout at that commit runs in place, and a
change to the working tree during the run voids the result and reruns on a temporary detached worktree of the commit;
a dirty checkout, or one at another commit, runs on that worktree at once. The worktree is removed afterwards. The
gate's own code (this file and the hook) still runs from the checkout. Without --head the steps run on the working
tree, uncommitted edits included.

The steps are those of the jobs the `ci` job waits for in .github/workflows/pd2rx-ci.yml, one job after the other, minus
the setup of GitHub's machines (SETUP_STEPS), which `prepare_environment` replaces. pd2rx/tests/test_ci_local.py fails
when the two lists differ. The plugin build runs only when the range changes a file it can read (plugin_needed.py), or with --full;
it is always the whole build, where a pull request's CI builds only what the change reaches (affected_build.py). The run
stops at the first failing step, prints its name and output, and exits 1.

With --head a pass of the full steps is recorded under the pushed commit's tree ID, whether the plugin step ran, and a
hash of this file, in `pd2rx-ci-passed` in the git common dir (shared by every worktree, newest 200 kept). A later push of the
same tree (a rebase or amend that changes no content, the same commit under another branch name, a retry after a failed
upload) prints `pre-push: tree <id> already passed, skipping` and exits 0 without running a step; GitHub CI still runs
everything. Any content change is a new tree and runs every step. A failed or interrupted run records nothing.

One plugin build runs per machine at a time (BRODIABLO/Diablo#965, #1862): the compiler is the one heavy resource the
runs share, so only the "Plugin build and tests" step takes the machine's lock. The other steps only read their own
checkout and run at once with any other run, and a range that needs no plugin build never waits. A run that needs the
lock while another holds it waits its turn, first come first served (BRODIABLO/Diablo#1569): it says who holds it and
how many runs are ahead, and gives up with exit 75 after an hour (PD2RX_CI_WAIT sets the limit in seconds).

First a full run checks the layout ratchet, the rule registry and the player changelog, which take seconds, on the same
commit. The full steps run them again, so the gate stays `pd2rx-ci`'s job.

The Wiki step reads the imported wiki text only when `PD2RX_WIKI_CHECKOUT` names a pd2rX-wiki checkout.

Needs a Python with numpy, Pillow, PyYAML and scipy on a path without accents (the install tests build a .cmd file from
sys.executable), and the pinned ruff beside it or on PATH. A Python that fails a precondition stops the run at once,
naming the fix.
"""

from __future__ import annotations

import argparse
import contextlib
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import plugin_needed as plugin_inputs  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
WORKFLOW = ".github/workflows/pd2rx-ci.yml"
ZEROS = "0" * 40
BUSY = 75  # the exit code of a run that gave up waiting for the machine's gate lock (EX_TEMPFAIL); the hook words it
WAIT_SECONDS = 3600.0  # how long a run waits its turn, unless PD2RX_CI_WAIT says otherwise
POLL_SECONDS = 1.0
REPORT_SECONDS = 60.0  # a waiting run repeats its line this often, and at once when the holder or the count changes
# not "pd2rx-gate-": the gate of an older checkout removes every folder of that name, in use or not
GATE_CHECKOUT = "pd2rx-run-"
QUICK_CHECKOUT = "pd2rx-quick-"
LIVE_SUFFIX = ".live"  # beside a temporary checkout, locked for as long as its run lives
STALE_SECONDS = 3600  # a temporary checkout without that file is a killed run's leftover only when this old
LOCK_NAME = "pd2rx-ci-local.lock"
PASSES_NAME = "pd2rx-ci-passed"  # the trees whose pushes passed every step, in the git common dir
PASSES_KEPT = 200

# The steps that set up GitHub's machines: a clone here has the toolkit, the packages and the history's files. And the
# question which plugin_needed() answers here.
SETUP_STEPS = ("Environment", "Pin the toolkit", "Python packages", "Wiki text", "Compared files", "Plugin inputs",
               "Affected plugins")


@dataclass(frozen=True)
class Step:
    name: str  # the workflow step's `name`
    commands: tuple  # argv lists; "python" and "ruff" are resolved at run time
    markers: tuple  # text each command has in the workflow step's `run`, so a changed command fails the sync test
    plugin: bool = False  # runs only when the range touches the plugins or with --full


STEPS = (
    Step("Tool tests", (("python", "pd2rx/tools/run_tests.py", "tools/tests"),),
         ("python pd2rx/tools/run_tests.py tools/tests",)),
    Step("Ruff", (("ruff", "check", "."),), ("ruff check .",)),
    Step("Register tests", (("python", "pd2rx/tools/run_tests.py", "pd2rx/tests"),),
         ("python pd2rx/tools/run_tests.py pd2rx/tests",)),
    Step("Customization register", (("python", "pd2rx/tools/check_customizations.py"),),
         ("python pd2rx/tools/check_customizations.py",)),
    # CI passes the PR's base branch; the base is always main here.
    Step("Player changelog", (("python", "pd2rx/tools/check_changelog.py", "--base", "origin/main"),),
         ("python pd2rx/tools/check_changelog.py",)),
    # reads the wiki text only when PD2RX_WIKI_CHECKOUT names a pd2rX-wiki checkout
    Step("Wiki", (("python", "pd2rx/tools/check_wiki.py", "--base", "origin/main"),),
         ("python pd2rx/tools/check_wiki.py",)),
    Step("Plugin build and tests",
         (("powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "plugin\\build.ps1", "-Tests"),),
         ("powershell -NoProfile -ExecutionPolicy Bypass -File plugin\\build.ps1 -Tests",), plugin=True),
)

# Run before a full run joins the queue, so a failure that takes seconds is not found after the wait and the build
# (BRODIABLO/Diablo#1569). STEPS runs them all again.
QUICK_STEPS = (
    Step("Layout", (("python", "-m", "unittest", "tools/tests/test_layout.py"),), ()),
    Step("Rule registry", (("python", "-m", "unittest", "tools/tests/test_rule_registry.py"),), ()),
    Step("Player changelog", (("python", "pd2rx/tools/check_changelog.py", "--base", "origin/main"),), ()),
)

# All that a push to a branch other than main runs (--quick): CI runs STEPS before the merge.
BRANCH_STEPS = (*QUICK_STEPS, *(step for step in STEPS if step.name in ("Ruff", "Wiki")))


# git exports these to a hook so its own helpers find the pushed repository; here they would point every other
# repository (the toolkit, the tests' throwaway repos) at this one
GIT_LOCATORS = ("GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE", "GIT_PREFIX", "GIT_COMMON_DIR", "GIT_OBJECT_DIRECTORY",
                "GIT_ALTERNATE_OBJECT_DIRECTORIES", "GIT_QUARANTINE_PATH", "GIT_NAMESPACE")
INJECTED_GIT_CONFIG = re.compile(r"GIT_CONFIG_(COUNT|PARAMETERS|KEY_\d+|VALUE_\d+)", re.IGNORECASE)


def scrub_git_env(env) -> None:
    """Remove the variables a git hook inherits that name the repository being pushed."""
    for name in GIT_LOCATORS:
        env.pop(name, None)


def fixture_environment(env) -> dict:
    """Copy the environment without command-line Git config inherited from the caller."""
    return {name: value for name, value in env.items() if not INJECTED_GIT_CONFIG.fullmatch(name)}


class GateBusy(Exception):
    """Another gate run holds the machine's lock; the message names it."""


def lock_path() -> Path:
    """One file per machine, whatever TEMP the caller's shell sets (a lane's shell and the user's differ). The tests set
    PD2RX_CI_LOCK so a test of main() does not meet the lock of the gate that runs it."""
    if os.environ.get("PD2RX_CI_LOCK"):
        return Path(os.environ["PD2RX_CI_LOCK"])
    windir = os.environ.get("SystemRoot")
    return (Path(windir) / "Temp" if windir else Path("/tmp")) / LOCK_NAME


def describe_holder(path: Path) -> str:
    """Who wrote the lock file last: "pid N, <worktree>, since HH:MM:SS (M min ago)". Byte 0 is the locked one, and
    Windows refuses a read of it, so the text starts at byte 1."""
    try:
        with open(path, "rb") as f:
            f.seek(1)
            pid, since, where = (f.read().decode("utf-8", "replace").split("\t") + ["", "", ""])[:3]
        started = int(since)
    except (OSError, ValueError):
        return "an unknown run"
    when = datetime.fromtimestamp(started).strftime("%H:%M:%S")
    return f"pid {pid}, {where or 'an unknown worktree'}, since {when} ({max(0, time.time() - started) / 60:.0f} min ago)"


def _lock_byte(f, lock: bool) -> None:
    f.seek(0)
    if os.name == "nt":
        import msvcrt
        msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK if lock else msvcrt.LK_UNLCK, 1)
    else:
        import fcntl
        fcntl.flock(f, (fcntl.LOCK_EX | fcntl.LOCK_NB) if lock else fcntl.LOCK_UN)


def _open_lock(path: Path):
    return os.fdopen(os.open(path, os.O_RDWR | os.O_CREAT | getattr(os, "O_BINARY", 0)), "r+b")


def _try_lock(f) -> bool:
    try:
        _lock_byte(f, True)
    except OSError:
        return False
    return True


def _write_owner(f, label: str) -> None:
    """What describe_holder reads, from byte 1: byte 0 is the locked one."""
    f.seek(1)
    f.write(f"{os.getpid()}\t{int(time.time())}\t{label}".encode("utf-8"))
    f.truncate()
    f.flush()


@contextlib.contextmanager
def _guard(path: Path):
    """Serialize a change that takes milliseconds. The OS frees the lock if its holder dies."""
    with _open_lock(path) as f:
        while not _try_lock(f):
            time.sleep(0.02)
        try:
            yield
        finally:
            _lock_byte(f, False)


def _waiting(ticket: Path) -> bool:
    """Whether the run that made `ticket` still waits: it holds the ticket's lock for as long as it lives, so a ticket
    that can be locked is a dead run's and is removed. The caller holds the queue guard."""
    try:
        f = open(ticket, "r+b")
    except FileNotFoundError:
        return False
    except OSError:
        return True
    with f:
        if not _try_lock(f):
            return True
        _lock_byte(f, False)
    with contextlib.suppress(OSError):
        ticket.unlink()
    return False


def _wait_turn(gate, path: Path, label: str, wait: float) -> None:
    """Lock `gate` in arrival order. Each run holds a numbered ticket in `<lock>.queue` and only the lowest live one
    tries the lock. Raises GateBusy after `wait` seconds. A checkout with the older gate takes the same lock without a
    ticket: it is waited for like any holder, and can get in ahead of the queue."""
    folder = path.with_name(path.name + ".queue")
    try:
        folder.mkdir(exist_ok=True)
        with _guard(folder / "guard"):
            numbers = [int(p.stem) for p in folder.glob("*.ticket") if p.stem.isdigit()]
            ticket = folder / f"{max(numbers, default=0) + 1:012d}.ticket"
            mine = _open_lock(ticket)
            _lock_byte(mine, True)
            _write_owner(mine, label)
    except OSError as err:
        print(f"warn: the gate queue {folder} cannot be used ({err}); not waiting", flush=True)
        if _try_lock(gate):
            return
        raise GateBusy(describe_holder(path)) from None
    started, said, said_at = time.monotonic(), None, 0.0
    try:
        while True:
            with _guard(folder / "guard"):
                ahead = sum(_waiting(p) for p in sorted(folder.glob("*.ticket")) if p.name < ticket.name)
            if _try_lock(gate):
                if not ahead:
                    return
                _lock_byte(gate, False)  # free, but it is an earlier run's turn
                holder = "nobody (the next run is taking it)"
            else:
                holder = describe_holder(path)
            queued = f"{ahead} queued ahead of this one"
            now = time.monotonic()
            if now - started >= wait:
                raise GateBusy(f"held by {holder}; {queued}; waited {(now - started) / 60:.0f} min")
            state = (holder.rsplit(" (", 1)[0], ahead)
            if state != said or now - said_at >= REPORT_SECONDS:
                print(f"wait Gate busy: held by {holder}; {queued} (waited {(now - started) / 60:.0f} of "
                      f"{wait / 60:.0f} min)", flush=True)
                said, said_at = state, now
            time.sleep(POLL_SECONDS)
    finally:
        with contextlib.suppress(OSError), _guard(folder / "guard"):
            _lock_byte(mine, False)
            mine.close()
            ticket.unlink()


def wait_limit() -> float:
    try:
        return float(os.environ.get("PD2RX_CI_WAIT") or WAIT_SECONDS)
    except ValueError:
        return WAIT_SECONDS


@contextlib.contextmanager
def single_gate(path: Path, label: str, wait: float = 0.0):
    """Hold the machine's gate lock for the run, waiting up to `wait` seconds for the turn, else raise GateBusy naming
    the holder. The OS drops the lock when its holder exits, so a crashed run leaves none behind (the file stays). A lock
    file that cannot be opened is no reason to refuse a push: the run goes ahead without it."""
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        f = _open_lock(path)
    except OSError as err:
        print(f"warn: the gate lock {path} cannot be opened ({err}); running without it", flush=True)
        yield
        return
    with f:
        _wait_turn(f, path, label, wait)
        try:
            _write_owner(f, label)
            yield
        finally:
            _lock_byte(f, False)


def git(repo: Path, *args: str, check: bool = True) -> str:
    result = subprocess.run(["git", "-C", str(repo), *args], capture_output=True, text=True, encoding="utf-8")
    if check and result.returncode:
        raise RuntimeError(f"git {' '.join(args)}: {result.stderr.strip()}")
    return result.stdout.strip() if result.returncode == 0 else ""


def workflow_pin(package: str, repo: Path = REPO) -> str | None:
    """The `package==version` pin of the workflow's Python packages step."""
    match = re.search(rf"\b{re.escape(package)}==([0-9][0-9A-Za-z.]*)", (repo / WORKFLOW).read_text(encoding="utf-8"))
    return match.group(1) if match else None


def changed_paths(repo: Path, base: str | None, head: str) -> list[str]:
    """Paths the pushed range changes. A new branch (no base, all zeros, or a base this clone lacks, as after a force
    push) is compared with its merge base with origin/main, which is what the pull request would show."""
    if base and base != ZEROS and git(repo, "cat-file", "-t", base, check=False) == "commit":
        span = f"{base}..{head}"
    else:
        span = f"{git(repo, 'merge-base', 'origin/main', head)}..{head}"
    return [p for p in git(repo, "diff", "--name-only", "--no-renames", span).splitlines() if p]


def plugin_needed(paths: list[str], full: bool = False) -> bool:
    return full or any(map(plugin_inputs.reads, paths))


class CheckoutFailed(Exception):
    """The temporary checkout of the pushed commit could not be made."""


@contextlib.contextmanager
def commit_checkout(repo: Path, commit: str, parent: Path, prefix: str = GATE_CHECKOUT):
    """A temporary detached worktree of `commit` in a new folder under `parent`, removed afterwards. The gate runs there,
    so an uncommitted edit to the files the steps test, even one made during the run, can neither fail nor pass the push
    (BRODIABLO/Diablo#1156). Runs share `parent`, so each holds the lock of a file beside its folder while it lives. A
    `prefix` folder whose file is free is a killed run's leftover (or one a lingering build process kept open) and is
    removed first; a folder without the file is removed once it is an hour old."""
    try:
        parent.mkdir(parents=True, exist_ok=True)
        remove_leftovers(parent, prefix)
        git(repo, "worktree", "prune", check=False)
        folder = Path(tempfile.mkdtemp(prefix=prefix, dir=parent))
        live = folder.with_name(folder.name + LIVE_SUFFIX)
        mine = _open_lock(live)
        _lock_byte(mine, True)
    except OSError as err:
        raise CheckoutFailed(str(err)) from err
    try:
        try:
            git(repo, "worktree", "add", "-q", "--detach", str(folder), commit)
        except RuntimeError as err:
            raise CheckoutFailed(str(err)) from err
        yield folder
    finally:
        git(repo, "worktree", "remove", "--force", str(folder), check=False)
        shutil.rmtree(folder, ignore_errors=True)
        git(repo, "worktree", "prune", check=False)
        with contextlib.suppress(OSError):
            _lock_byte(mine, False)
            mine.close()
            live.unlink()


def remove_leftovers(parent: Path, prefix: str) -> None:
    """Remove the `prefix` checkouts under `parent` that no live run uses (commit_checkout)."""
    for folder in parent.glob(f"{prefix}*"):
        if not folder.is_dir():
            continue
        live = folder.with_name(folder.name + LIVE_SUFFIX)
        if live.exists():
            if _waiting(live):  # locked: its run is alive. A free one is removed here
                continue
        elif time.time() - folder.stat().st_mtime <= STALE_SECONDS:
            continue
        shutil.rmtree(folder, ignore_errors=True)


def find_toolkit(repo: Path) -> Path | None:
    """D2R_TOOLKIT, else the nearest d2rAI-toolkit up the tree (what plugin/build.ps1 does)."""
    if os.environ.get("D2R_TOOLKIT"):
        return Path(os.environ["D2R_TOOLKIT"])
    for parent in repo.resolve().parents:
        if (parent / "d2rAI-toolkit" / "tools" / "ToolkitPath.ps1").exists():
            return parent / "d2rAI-toolkit"
    return None


def toolkit_pin(repo: Path) -> str:
    for line in (repo / "toolkit.version").read_text(encoding="utf-8").splitlines():
        if re.fullmatch(r"\s*[0-9a-fA-F]{40}\s*", line):
            return line.strip().lower()
    return ""


def resolve_ruff() -> str | None:
    beside = Path(sys.executable).parent
    for folder in (beside, beside / "Scripts"):
        for name in ("ruff.exe", "ruff"):
            if (folder / name).exists():
                return str(folder / name)
    return shutil.which("ruff")


def ascii_temp(env, repo: Path) -> Path | None:
    """The temp folder to use instead of TEMP when TEMP's path has accents, else None."""
    # an 8.3 short name (C:\Users\VINCEN~1) is ASCII, but Python and git expand it to the accented long path
    if all(os.path.realpath(env[n]).isascii() for n in ("TEMP", "TMP", "TMPDIR") if env.get(n)):
        return None
    # not under %SystemRoot%\Temp: a user may not list that folder, and the MSBuild of Visual Studio 2026 fails on a TEMP there
    shared = os.environ.get("ProgramData")  # os.environ is case-insensitive on Windows; a copy of it is not
    temp = (Path(shared) if shared else Path(repo.anchor) / "Temp") / "pd2rx-ci-local"
    temp.mkdir(parents=True, exist_ok=True)
    return temp


def prepare_environment(tree: Path, home: Path | None = None) -> tuple[dict, dict, list[str]]:
    """(environment, tool paths, problems): what the workflow's Environment, Pin the toolkit and Python packages steps set.
    `tree` is the folder the steps run in; the toolkit is looked for above `home` (default `tree`), the pushing checkout."""
    env, problems = dict(os.environ), []
    if not os.path.realpath(sys.executable).isascii():
        problems.append(
            f"this Python's path has accents ({sys.executable}); the install tests fail on it. Use a Python on an ASCII path:\n"
            "    py -3 -m venv C:\\pd2rx-venv\n"
            "    C:\\pd2rx-venv\\Scripts\\python.exe -m pip install numpy==2.5.4 Pillow==13.0.0 PyYAML==6.0.3 scipy==1.18.1 "
            f"ruff=={workflow_pin('ruff', tree)}\n"
            "  then set PYTHON=C:\\pd2rx-venv\\Scripts\\python.exe (the pre-push hook honours it).")
    temp = ascii_temp(env, tree)
    if temp:
        # CI sets TEMP and TMP to the runner temp: git output decoding breaks on an accented profile path.
        for n in ("TEMP", "TMP", "TMPDIR"):
            if n != "TMPDIR" or n in env:
                env[n] = str(temp)
    ruff, pin = resolve_ruff(), workflow_pin("ruff", tree)
    install = f"python -m pip install ruff=={pin}"
    if not ruff:
        problems.append(f"ruff is not installed, and {WORKFLOW} runs it: {install}")
    else:
        version = subprocess.run([ruff, "--version"], capture_output=True, text=True).stdout.split()[-1:]
        if version != [pin]:
            problems.append(f"ruff {version[0] if version else '?'} found, {WORKFLOW} pins {pin}: {install}")
    toolkit, pinned = find_toolkit(home or tree), toolkit_pin(tree)
    if not toolkit or not (toolkit / ".git").exists():
        problems.append("no d2rAI-toolkit: set D2R_TOOLKIT to a clone, or clone it beside a parent folder of this checkout "
                        "(https://github.com/Project-Resurrected/d2rAI-toolkit)")
    elif git(toolkit, "rev-parse", "HEAD", check=False).lower() != pinned:
        problems.append(f"the toolkit at {toolkit} is not at toolkit.version ({pinned}):\n"
                        f"    git -C \"{toolkit}\" worktree add --detach <folder> {pinned}\n"
                        "  then set D2R_TOOLKIT to <folder>")
    else:
        env["D2R_TOOLKIT"] = str(toolkit)
        env["PYTHONPATH"] = os.pathsep.join(filter(None, [str(toolkit), env.get("PYTHONPATH")]))
    return env, {"python": sys.executable, "ruff": ruff or "ruff"}, problems


def run_steps(steps, repo: Path, env: dict, tools: dict, run_plugin: bool, runner=subprocess.run,
              build_turn=contextlib.nullcontext) -> tuple[bool, str]:
    """Run the steps in order. (True, "") on success, else (False, "<step name>"): a step's failure stops the run. The
    plugin step runs inside `build_turn()`, the machine's lock, and is skipped when that yields true."""
    for step in steps:
        if step.plugin and not run_plugin:
            print(f"skip {step.name}: no change the plugin build reads (--full runs it)", flush=True)
            continue
        with build_turn() if step.plugin else contextlib.nullcontext() as passed:
            if passed:
                print(f"skip {step.name}: another run passed this tree while this one waited", flush=True)
            elif not run_step(step, repo, env, tools, runner):
                return False, step.name
    return True, ""


def run_step(step: Step, repo: Path, env: dict, tools: dict, runner) -> bool:
    started = time.monotonic()
    for argv in step.commands:
        # On Windows, a test that restores os.environ can drop empty values from the native environment.
        # Git then receives GIT_CONFIG_COUNT but cannot find the matching GIT_CONFIG_VALUE.
        tests = argv[:3] == ("python", "-m", "unittest") or argv[:2] == ("python", "pd2rx/tools/run_tests.py")
        child_env = fixture_environment(env) if tests else env
        argv = [tools.get(argv[0], argv[0]), *argv[1:]]
        result = runner(argv, cwd=repo, env=child_env, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if result.returncode:
            print(f"FAIL {step.name}: {' '.join(argv)} exited {result.returncode}\n", flush=True)
            print((result.stdout or "") + (result.stderr or ""), flush=True)
            print(f"FAIL {step.name}", flush=True)
            return False
    print(f"ok   {step.name} ({time.monotonic() - started:.0f}s)", flush=True)
    return True


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    scope = parser.add_mutually_exclusive_group()
    scope.add_argument("--full", action="store_true", help="also run the plugin build and tests")
    scope.add_argument("--quick", action="store_true", help="run only the quick checks of a push to a branch")
    parser.add_argument("--base", help="the remote's current commit for the pushed ref (zeros: a new branch)")
    parser.add_argument("--head", help="the commit being pushed: the steps run on a temporary checkout of it, not on "
                                       "the working tree (default: the working tree, compared at HEAD)")
    args = parser.parse_args(argv)
    scrub_git_env(os.environ)
    for stream in (sys.stdout, sys.stderr):  # a step's output may hold characters the console code page lacks
        stream.reconfigure(errors="replace")
    key = pass_key(REPO, args)
    if key and key in passed_keys(REPO):
        print(f"pre-push: tree {key[0][:12]} already passed, skipping", flush=True)
        return 0
    if args.quick:  # not recorded: a later push of this tree to main runs every step
        return on_pushed_commit(args, lambda tree: run_in(tree, False, BRANCH_STEPS), QUICK_CHECKOUT)
    code = quick_checks(args)
    if code:
        return code
    try:
        code = gate(args, key)
    except GateBusy as busy:
        print(f"FAIL Gate busy: the turn on {lock_path()} did not come ({busy}).\n"
              "One plugin build runs at a time (BRODIABLO/Diablo#965). Push or run this again; PD2RX_CI_WAIT sets how "
              "many seconds a run waits.", flush=True)
        return BUSY
    if code == 0 and key:
        record_pass(REPO, key)
    return code


@contextlib.contextmanager
def build_turn(key=None):
    """The machine's turn for the plugin build. Yields true when the wait made the build pointless: another run passed
    the tree of `key` meanwhile."""
    with single_gate(lock_path(), str(REPO), wait_limit()):
        yield bool(key) and key in passed_keys(REPO)


def gate_version() -> str:
    """A hash of this file: a change to the gate's steps or its logic voids every recorded pass."""
    return hashlib.sha1(Path(__file__).read_bytes()).hexdigest()[:12]


def pass_key(repo: Path, args) -> tuple[str, str, str] | None:
    """(tree, plugin, gate version) of a pushed commit, the key a pass is recorded under; None without --head or when it
    cannot be read. The tree is the commit's content, so a rebase or amend that keeps it, or the same commit pushed
    under another branch name, has the same tree; toolkit.version and the workflow's pins are in it. `plugin` is "1"
    when the plugin step runs. A pass with the plugin step also covers a run that would skip it."""
    if not args.head:
        return None
    try:
        tree = git(repo, "rev-parse", "--verify", "--quiet", f"{args.head}^{{tree}}")
        plugin = plugin_needed(changed_paths(repo, args.base, args.head), args.full)
    except RuntimeError:
        return None
    return (tree, "1" if plugin else "0", gate_version()) if tree else None


def passes_file(repo: Path) -> Path | None:
    """The record of passed trees: one file in the git common dir, so every worktree of the clone shares it."""
    common = git(repo, "rev-parse", "--path-format=absolute", "--git-common-dir", check=False)
    return Path(common) / PASSES_NAME if common else None


def passed_keys(repo: Path) -> set[tuple[str, str, str]]:
    """The recorded keys; a pass with the plugin step also stands for the same tree without it."""
    path = passes_file(repo)
    try:
        lines = path.read_text(encoding="utf-8").splitlines() if path else []
    except OSError:
        return set()
    keys = set()
    for line in lines:
        parts = tuple(line.split())
        if len(parts) == 3:
            keys.add(parts)
            if parts[1] == "1":
                keys.add((parts[0], "0", parts[2]))
    return keys


def record_pass(repo: Path, key: tuple[str, str, str]) -> None:
    """Add `key`, keeping the newest PASSES_KEPT lines. A record that cannot be written costs only a rerun next time."""
    path = passes_file(repo)
    if not path:
        return
    try:
        with _guard(path.with_name(path.name + ".guard")):  # runs end at once: one writes at a time
            lines = path.read_text(encoding="utf-8").splitlines() if path.exists() else []
            lines = [line for line in lines if tuple(line.split()) != key] + [" ".join(key)]
            path.write_text("\n".join(lines[-PASSES_KEPT:]) + "\n", encoding="utf-8")
    except OSError as err:
        print(f"warn: the pass record {path} cannot be written ({err})", flush=True)


def range_needs_plugin(args) -> bool | None:
    """Whether the range needs the plugin step; None, with the reason printed, when the range cannot be read."""
    try:
        return plugin_needed(changed_paths(REPO, args.base, args.head or "HEAD"), args.full)
    except RuntimeError as err:
        print(f"FAIL range: {err}\nFetch origin first: git fetch origin main", flush=True)
        return None


def quick_checks(args) -> int:
    """QUICK_STEPS and the machine's preconditions on the pushed commit, without the gate lock."""
    run_plugin = range_needs_plugin(args)
    if run_plugin is None:
        return 1
    return on_pushed_commit(args, lambda tree: run_in(tree, run_plugin, QUICK_STEPS), QUICK_CHECKOUT)


def gate(args, key=None) -> int:
    run_plugin = range_needs_plugin(args)
    if run_plugin is None:
        return 1
    turn = lambda: build_turn(key)  # noqa: E731
    return on_pushed_commit(args, lambda tree: run_in(tree, run_plugin, build_turn=turn), GATE_CHECKOUT)


def on_pushed_commit(args, run, prefix: str) -> int:
    """`run(tree)` on the commit being pushed, or on the working tree without --head."""
    if not args.head:
        return run(REPO)
    pushed = git(REPO, "rev-parse", "--verify", "--quiet", f"{args.head}^{{commit}}", check=False)
    before = tree_state(REPO)
    if before == (pushed, ""):
        # The checkout is the pushed commit and clean: run in place, keeping the incremental plugin build, unless an
        # edit during the run voids the result (BRODIABLO/Diablo#1156).
        code = run(REPO)
        if tree_state(REPO) == before:
            return code
        print("note: the working tree changed during the run, so its result does not count: rerunning on a checkout "
              "of the pushed commit", flush=True)
    else:
        print("note: the working tree has uncommitted changes or is not at the pushed commit: running on a checkout of "
              "the pushed commit", flush=True)
    started = time.monotonic()
    try:
        parent = ascii_temp(os.environ, REPO) or Path(tempfile.gettempdir())
        with commit_checkout(REPO, args.head, parent, prefix) as tree:
            print(f"ok   Checkout of {args.head[:12]} ({time.monotonic() - started:.0f}s)", flush=True)
            return run(tree)
    except CheckoutFailed as err:
        print(f"FAIL Checkout of {args.head}: {err}", flush=True)
        return 1


def tree_state(repo: Path) -> tuple[str, str]:
    """(HEAD, `git status`) of the checkout. Two equal states bracket a run no commit or edit touched, except an edit
    undone before the run ended; ignored files are not covered, as CI has none."""
    return (git(repo, "rev-parse", "HEAD", check=False),
            git(repo, "status", "--porcelain", "--untracked-files=all", check=False))


def plugin_tool_problems(env: dict) -> list[str]:
    """What the plugin step needs on PATH, checked before the other steps run: without it the build fails only after
    them, minutes into the run."""
    if shutil.which("cmake", path=env.get("PATH")):
        return []
    return ["cmake is not on PATH, and plugin\\build.ps1 runs it: add the Visual Studio CMake folder "
            "(...\\Common7\\IDE\\CommonExtensions\\Microsoft\\CMake\\CMake\\bin) to PATH"]


def run_in(tree: Path, run_plugin: bool, steps=None, build_turn=contextlib.nullcontext) -> int:
    """Run the steps in `tree`: the pushing checkout, or a temporary checkout of the pushed commit."""
    env, tools, problems = prepare_environment(tree, REPO)
    if run_plugin:
        problems += plugin_tool_problems(env)
    if problems:
        print("FAIL Environment:\n  " + "\n  ".join(problems), flush=True)
        return 1
    ok, _ = run_steps(STEPS if steps is None else steps, tree, env, tools, run_plugin, build_turn=build_turn)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
