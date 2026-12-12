"""Run `pd2rx-ci`'s `ci` job steps locally, in the workflow's order (BRODIABLO/Diablo#869).

Usage:
    python pd2rx/tools/ci_local.py                       # the branch against origin/main, as a pull request is
    python pd2rx/tools/ci_local.py --full                # also build the plugins and run their tests
    python pd2rx/tools/ci_local.py --base <sha> --head <sha>   # a pushed range, as pd2rx/hooks/pre-push passes it

The steps are the `ci` job's steps in .github/workflows/pd2rx-ci.yml, minus the runner setup (Environment, Pin the
toolkit, Python packages), which `prepare_environment` replaces. pd2rx/tests/test_ci_local.py fails when the two lists
differ. The plugin build runs only when the range changes plugin/ or toolkit.version, or with --full. The run stops at
the first failing step, prints its name and output, and exits 1.

One gate runs per machine at a time (BRODIABLO/Diablo#965): a second run finds the lock held, names the run that holds it
and exits 75 at once, because two runs at once stalled for 30+ minutes in lane #856.

Needs a Python with numpy, Pillow and PyYAML on a path without accents (the install tests build a .cmd file from
sys.executable), and the pinned ruff beside it or on PATH. A Python that fails a precondition stops the run at once,
naming the fix.
"""

from __future__ import annotations

import argparse
import contextlib
import os
import re
import shutil
import subprocess
import sys
import time
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
WORKFLOW = ".github/workflows/pd2rx-ci.yml"
ZEROS = "0" * 40
BUSY = 75  # the exit code of a run that found the machine's gate lock held (EX_TEMPFAIL); pd2rx/hooks/pre-push words it
LOCK_NAME = "pd2rx-ci-local.lock"
PLUGIN_TRIGGERS = ("plugin/", "toolkit.version")

# The workflow's runner-setup steps: the machine's job, not the gate's.
SETUP_STEPS = ("Environment", "Pin the toolkit", "Python packages")


@dataclass(frozen=True)
class Step:
    name: str  # the workflow step's `name`
    commands: tuple  # argv lists; "python" and "ruff" are resolved at run time
    markers: tuple  # text each command has in the workflow step's `run`, so a changed command fails the sync test
    plugin: bool = False  # runs only when the range touches the plugins or with --full


STEPS = (
    Step("Tool tests", (("python", "-m", "unittest", "discover", "-s", "tools/tests"),),
         ("python -m unittest discover -s tools/tests",)),
    Step("Ruff", (("ruff", "check", "."),), ("ruff check .",)),
    Step("Customization register",
         (("python", "-m", "unittest", "discover", "-s", "pd2rx/tests"), ("python", "pd2rx/tools/check_customizations.py")),
         ("python -m unittest discover -s pd2rx/tests", "python pd2rx/tools/check_customizations.py")),
    # CI passes the PR's base branch; the base is always main here.
    Step("Player changelog", (("python", "pd2rx/tools/check_changelog.py", "--base", "origin/main"),),
         ("python pd2rx/tools/check_changelog.py",)),
    Step("Plugin build and tests",
         (("powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "plugin\\build.ps1", "-Tests"),),
         ("powershell -NoProfile -ExecutionPolicy Bypass -File plugin\\build.ps1 -Tests",), plugin=True),
)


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


@contextlib.contextmanager
def single_gate(path: Path, label: str):
    """Hold the machine's gate lock for the run, or raise GateBusy naming the holder. The OS drops the lock when its
    holder exits, so a crashed run leaves none behind. A lock file that cannot be opened is no reason to refuse a push:
    the run goes ahead without it."""
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        f = os.fdopen(os.open(path, os.O_RDWR | os.O_CREAT | getattr(os, "O_BINARY", 0)), "r+b")
    except OSError as err:
        print(f"warn: the gate lock {path} cannot be opened ({err}); running without it", flush=True)
        yield
        return
    with f:
        try:
            _lock_byte(f, True)
        except OSError:
            raise GateBusy(describe_holder(path)) from None
        try:
            f.seek(1)
            f.write(f"{os.getpid()}\t{int(time.time())}\t{label}".encode("utf-8"))
            f.truncate()
            f.flush()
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
    return full or any(p.startswith(PLUGIN_TRIGGERS) for p in paths)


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


def prepare_environment(repo: Path) -> tuple[dict, dict, list[str]]:
    """(environment, tool paths, problems): what the workflow's Environment, Pin the toolkit and Python packages steps set."""
    env, problems = dict(os.environ), []
    if not os.path.realpath(sys.executable).isascii():
        problems.append(
            f"this Python's path has accents ({sys.executable}); the install tests fail on it. Use a Python on an ASCII path:\n"
            "    py -3 -m venv C:\\pd2rx-venv\n"
            "    C:\\pd2rx-venv\\Scripts\\python.exe -m pip install numpy==2.5.4 Pillow==13.0.0 PyYAML==6.0.3 "
            f"ruff=={workflow_pin('ruff', repo)}\n"
            "  then set PYTHON=C:\\pd2rx-venv\\Scripts\\python.exe (the pre-push hook honours it).")
    names = ("TEMP", "TMP", "TMPDIR")
    # an 8.3 short name (C:\Users\VINCEN~1) is ASCII, but Python and git expand it to the accented long path
    if not all(os.path.realpath(env[n]).isascii() for n in names if env.get(n)):
        # CI sets TEMP and TMP to the runner temp: git output decoding breaks on an accented profile path.
        windir = os.environ.get("SystemRoot")  # os.environ is case-insensitive on Windows; the copy in env is not
        temp = (Path(windir) / "Temp" if windir else Path(repo.anchor) / "Temp") / "pd2rx-ci-local"
        temp.mkdir(parents=True, exist_ok=True)
        for n in names:
            if n != "TMPDIR" or n in env:
                env[n] = str(temp)
    ruff, pin = resolve_ruff(), workflow_pin("ruff", repo)
    install = f"python -m pip install ruff=={pin}"
    if not ruff:
        problems.append(f"ruff is not installed, and {WORKFLOW} runs it: {install}")
    else:
        version = subprocess.run([ruff, "--version"], capture_output=True, text=True).stdout.split()[-1:]
        if version != [pin]:
            problems.append(f"ruff {version[0] if version else '?'} found, {WORKFLOW} pins {pin}: {install}")
    toolkit, pinned = find_toolkit(repo), toolkit_pin(repo)
    if not toolkit or not (toolkit / ".git").exists():
        problems.append("no d2rAI-toolkit: set D2R_TOOLKIT to a clone, or clone it beside a parent folder of this checkout "
                        "(https://github.com/synpoox/d2rAI-toolkit)")
    elif git(toolkit, "rev-parse", "HEAD", check=False).lower() != pinned:
        problems.append(f"the toolkit at {toolkit} is not at toolkit.version ({pinned}):\n"
                        f"    git -C \"{toolkit}\" worktree add --detach <folder> {pinned}\n"
                        "  then set D2R_TOOLKIT to <folder>")
    else:
        env["D2R_TOOLKIT"] = str(toolkit)
        env["PYTHONPATH"] = os.pathsep.join(filter(None, [str(toolkit), env.get("PYTHONPATH")]))
    return env, {"python": sys.executable, "ruff": ruff or "ruff"}, problems


def run_steps(steps, repo: Path, env: dict, tools: dict, run_plugin: bool, runner=subprocess.run) -> tuple[bool, str]:
    """Run the steps in order. (True, "") on success, else (False, "<step name>"): a step's failure stops the run."""
    for step in steps:
        if step.plugin and not run_plugin:
            print(f"skip {step.name}: no change under plugin/ or to toolkit.version (--full runs it)", flush=True)
            continue
        started = time.monotonic()
        for argv in step.commands:
            # On Windows, a test that restores os.environ can drop empty values from the native environment.
            # Git then receives GIT_CONFIG_COUNT but cannot find the matching GIT_CONFIG_VALUE.
            child_env = fixture_environment(env) if argv[:3] == ("python", "-m", "unittest") else env
            argv = [tools.get(argv[0], argv[0]), *argv[1:]]
            result = runner(argv, cwd=repo, env=child_env, capture_output=True, text=True, encoding="utf-8", errors="replace")
            if result.returncode:
                print(f"FAIL {step.name}: {' '.join(argv)} exited {result.returncode}\n", flush=True)
                print((result.stdout or "") + (result.stderr or ""), flush=True)
                print(f"FAIL {step.name}", flush=True)
                return False, step.name
        print(f"ok   {step.name} ({time.monotonic() - started:.0f}s)", flush=True)
    return True, ""


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--full", action="store_true", help="also run the plugin build and tests")
    parser.add_argument("--base", help="the remote's current commit for the pushed ref (zeros: a new branch)")
    parser.add_argument("--head", default="HEAD", help="the commit being pushed")
    args = parser.parse_args(argv)
    scrub_git_env(os.environ)
    for stream in (sys.stdout, sys.stderr):  # a step's output may hold characters the console code page lacks
        stream.reconfigure(errors="replace")
    try:
        with single_gate(lock_path(), str(REPO)):
            return gate(args)
    except GateBusy as busy:
        print(f"FAIL Gate busy: another pd2rx gate run holds {lock_path()} ({busy}).\n"
              "Concurrent gate runs stalled for over 30 minutes in lane #856 (BRODIABLO/Diablo#965), so a second run is "
              "refused. Wait for that run to end, then push or run this again.", flush=True)
        return BUSY


def gate(args) -> int:
    try:
        run_plugin = plugin_needed(changed_paths(REPO, args.base, args.head), args.full)
    except RuntimeError as err:
        print(f"FAIL range: {err}\nFetch origin first: git fetch origin main", flush=True)
        return 1
    env, tools, problems = prepare_environment(REPO)
    if problems:
        print("FAIL Environment:\n  " + "\n  ".join(problems), flush=True)
        return 1
    ok, _ = run_steps(STEPS, REPO, env, tools, run_plugin)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
