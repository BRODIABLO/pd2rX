"""Push through the pre-push gate in a process that outlives its caller (BRODIABLO/Diablo#1862).

Usage, from the worktree to push, with the environment a normal push needs:
    python pd2rx/tools/push_detached.py                       # git push -u origin <current branch>
    python pd2rx/tools/push_detached.py -- origin my-branch   # any `git push` arguments
    python pd2rx/tools/push_detached.py --status [<record>]   # this branch's newest push, or the named one

It returns at once and prints the record: `<record>.log` holds the push's output and `<record>.exit` the exit code of
`git push`, written when the push ends. Records are in `pd2rx-push/` in the git common dir, so any later session of any
worktree can read them. The gate runs as in a plain push (`core.hooksPath` is forced and --no-verify refused), so a
failed step gives a non-zero exit code and pushes nothing.

What is pushed is fixed when the tool is called: each source is replaced by its commit, so the push sends the commit its
gate checked, and a commit made meanwhile stays local, which the log and --status say in their last line
(BRODIABLO/Diablo#2255). Over HTTPS, git would otherwise read a branch name again after the gate. --all, --mirror and
patterns push by name only, so they are refused, and so is a `source:destination` whose destination does not start with
refs/, since git would look it up on the remote.

--status exits 0 when the push succeeded, 1 when it failed or its process ended without a result, 3 while it runs.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import re
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

import ci_local

FOLDER = "pd2rx-push"
RUNNING = 3
DEFAULT_WAIT = "14400"  # nobody sits waiting on a detached push, so one to main outlasts a long queue for the build


def records_folder(repo: Path) -> Path:
    return Path(ci_local.git(repo, "rev-parse", "--path-format=absolute", "--git-common-dir")) / FOLDER


def identity(branch: str) -> str:
    """The branch in a record's name: readable, and unlike that of any other branch ("fix/x" and "fix-x" read alike)."""
    readable = re.sub(r"[^A-Za-z0-9._-]+", "-", branch).strip("-") or "detached"
    return f"{readable}.{hashlib.sha1(branch.encode('utf-8')).hexdigest()[:8]}"


def part(record: Path, suffix: str) -> Path:
    return record.with_name(record.name + suffix)  # not with_suffix: a branch name may hold a dot


def held(path: Path) -> bool:
    """Whether the worker's lock file is locked: its process is alive."""
    try:
        f = open(path, "r+b")
    except FileNotFoundError:
        return False
    except OSError:
        return True
    with f:
        if not ci_local._try_lock(f):
            return True
        ci_local._lock_byte(f, False)
    return False


def state(record: Path) -> tuple[str, int | None]:
    """("running", None), ("finished", <exit code>) or ("lost", None): its process ended and left no exit code."""
    running = held(part(record, ".running"))  # before .exit: the worker writes that, then lets go
    try:
        return "finished", int(part(record, ".exit").read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return ("running" if running else "lost"), None


def report(record: Path) -> int:
    kind, code = state(record)
    log = part(record, ".log")
    if kind == "running":
        print(f"running: {record}\n  log {log}")
        return RUNNING
    if kind == "lost":
        print(f"FAILED: {record} ended without a result, so check the remote branch and push again\n  log {log}")
        return 1
    print(f"{'pushed' if code == 0 else 'FAILED'}: git push exited {code}\n  log {log}")
    for line in log.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("push_detached: pushed "):
            print(line.removeprefix("push_detached: "))
    return 0 if code == 0 else 1


BY_NAME = ("--all", "--branches", "--mirror")  # git reads every branch after the gate, and no source can be fixed
TAKES_VALUE = ("-o", "--push-option", "--repo", "--receive-pack", "--exec")


def short_flag(options: list[str], letter: str) -> bool:
    return any(re.fullmatch(r"-[46dfnquv]+", o) and letter in o for o in options)


def rev(repo: Path, *args: str) -> str:
    return ci_local.git(repo, "rev-parse", "--verify", "--quiet", *args, check=False)


def pin(repo: Path, args: list[str], branch: str) -> tuple[list[str], list[list[str]]]:
    """`git push` arguments with every source fixed to its object now, and for each branch pushed that way
    [branch, remote, remote ref, commit]. ValueError says why `args` are refused."""
    options, names = [], []
    rest = iter(args)
    for arg in rest:
        if arg.startswith("-") and arg != "-":
            options.append(arg)
            if arg in TAKES_VALUE:
                options.append(next(rest, ""))
        else:
            names.append(arg)
    if any(o in BY_NAME for o in options) or any("*" in n or n == ":" for n in names[1:]):
        raise ValueError("--all, --mirror and patterns push branches by name, so not only what the gate checked; "
                         "name them after --")
    if "--delete" in options or short_flag(options, "d"):
        return args, []  # destinations only
    remote, specs = (names[0], names[1:]) if names else ("", [])
    if not specs:
        if "--tags" in options or not branch:
            return args, []
        named = [o.removeprefix("--repo=") for o in options if o.startswith("--repo=")]
        named += [value for o, value in zip(options, options[1:]) if o == "--repo"]
        remote = remote or (named[-1] if named else "") or next(filter(None, (
            ci_local.git(repo, "config", "--get", key, check=False) for key in (
                f"branch.{branch}.pushRemote", "remote.pushDefault", f"branch.{branch}.remote"))), "origin")
        specs = [f"refs/heads/{branch}"]  # never the upstream's name, which may be main
    pinned, branches, tag = [], [], False
    for spec in specs:
        force, plain = ("+", spec[1:]) if spec.startswith("+") else ("", spec)
        source, _, dest = plain.partition(":")
        sha = "" if tag or not source else rev(repo, source)
        tag = spec == "tag"  # `tag <name>` is git's own form, and the gate does not read tags
        if tag or not sha:
            pinned.append(spec)  # a deletion, or a source git will refuse itself
            continue
        full = rev(repo, "--symbolic-full-name", source)
        if dest and not dest.startswith("refs/"):
            raise ValueError(f"name the destination of {spec} in full, refs/heads/... or refs/tags/...")
        dest = dest or full
        if not dest.startswith("refs/"):
            pinned.append(spec)  # no destination to name, as on a detached HEAD
            continue
        pinned.append(f"{force}{sha}:{dest}")
        if full.startswith("refs/heads/") and dest.startswith("refs/heads/"):
            branches.append([full.removeprefix("refs/heads/"), remote, dest, sha])
    return [*options, remote, *pinned], branches


def after_push(repo: Path, args: list[str], branches: list[list[str]], log) -> None:
    """What git does itself only for a push by name (the upstream of -u), then what stayed local."""
    upstream = ("--set-upstream" in args or short_flag(args, "u")) and not ("--dry-run" in args or short_flag(args, "n"))
    for branch, remote, dest, sha in branches:
        if upstream:
            ci_local.git(repo, "config", f"branch.{branch}.remote", remote, check=False)
            ci_local.git(repo, "config", f"branch.{branch}.merge", dest, check=False)
            log.write(f"push_detached: {branch} now tracks {dest} of {remote}\n".encode("utf-8"))
    for branch, _, _, sha in branches:
        tip = rev(repo, f"refs/heads/{branch}")
        if tip and tip != sha:
            log.write(f"push_detached: pushed {sha[:8]}; {branch} is now at {tip[:8]}, which was not checked and stays "
                      "local: push again\n".encode("utf-8"))


def work(record: Path, args: list[str], branches: list[list[str]]) -> int:
    """The detached process: run `git push`, then write its exit code."""
    with ci_local._open_lock(part(record, ".running")) as alive:
        while not ci_local._try_lock(alive):  # a --status may be testing it
            time.sleep(0.02)
        env = dict(os.environ, GIT_TERMINAL_PROMPT="0", GCM_INTERACTIVE="never", PYTHONUNBUFFERED="1")
        env.setdefault("PD2RX_CI_WAIT", DEFAULT_WAIT)
        with open(part(record, ".log"), "ab") as log:
            try:
                code = subprocess.run(["git", "-c", "core.hooksPath=pd2rx/hooks", "push", *args], env=env,
                                      stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT).returncode
            except OSError as err:
                log.write(f"git push could not start: {err}\n".encode("utf-8"))
                code = 1
            log.write(f"push_detached: git push exited {code}\n".encode("utf-8"))
            if code == 0:
                after_push(Path.cwd(), args, branches, log)
        partial = part(record, ".exit.tmp")
        partial.write_text(f"{code}\n", encoding="utf-8")
        os.replace(partial, part(record, ".exit"))
        ci_local._lock_byte(alive, False)
    return code


def start(repo: Path, args: list[str], branch: str, branches: list[list[str]]) -> Path:
    """Start the detached process for `git push <args>` in `repo` and return its record."""
    folder = records_folder(repo)
    folder.mkdir(parents=True, exist_ok=True)
    head = ci_local.git(repo, "rev-parse", "--short=8", "HEAD")
    record = folder / f"{datetime.now():%Y%m%d-%H%M%S%f}-{identity(branch)}-{head}-{os.getpid()}"
    command = [sys.executable, str(Path(__file__).resolve()), "--worker", str(record),
               *(word for each in branches for word in ("--follow", *each)), "--", *args]
    log = part(record, ".log")
    log.write_text(f"push_detached: git push {' '.join(args)} (in {repo}, HEAD {head})\n", encoding="utf-8")
    with open(log, "ab") as out:
        process = spawn(command, repo, out)
    deadline = time.monotonic() + 30  # return once the worker holds its lock, so --status never reads it as lost
    while time.monotonic() < deadline and process.poll() is None and state(record)[0] == "lost":
        time.sleep(0.05)
    return record


def spawn(command: list[str], cwd: Path, out) -> subprocess.Popen:
    options = dict(cwd=cwd, stdin=subprocess.DEVNULL, stdout=out, stderr=out)
    if os.name != "nt":
        return subprocess.Popen(command, start_new_session=True, **options)
    # a hidden console its children share (DETACHED_PROCESS would give each of them its own window)
    flags = subprocess.CREATE_NO_WINDOW | subprocess.CREATE_NEW_PROCESS_GROUP
    try:
        return subprocess.Popen(command, creationflags=flags | subprocess.CREATE_BREAKAWAY_FROM_JOB, **options)
    except OSError:  # the caller's job forbids leaving it
        print("warn: the push cannot leave its caller's job, so it ends if the caller's job is closed", flush=True)
        return subprocess.Popen(command, creationflags=flags, **options)


def newest(repo: Path, branch: str) -> Path | None:
    name = re.compile(rf"\d{{8}}-\d{{12}}-{re.escape(identity(branch))}-[0-9a-f]{{8,}}-\d+\.log")  # this branch, whole
    # the name starts with the start time; a log's own time moves while its push runs
    records = sorted(p for p in records_folder(repo).glob("*.log") if name.fullmatch(p.name))
    return records[-1].with_name(records[-1].name[:-len(".log")]) if records else None


def main(argv: list[str] | None = None, repo: Path | None = None) -> int:
    argv = list(sys.argv[1:] if argv is None else argv)
    args = []
    if "--" in argv:
        args, argv = argv[argv.index("--") + 1:], argv[:argv.index("--")]
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--status", nargs="?", const="", metavar="RECORD", help="report a push instead of starting one")
    parser.add_argument("--worker", metavar="RECORD", help=argparse.SUPPRESS)
    parser.add_argument("--follow", action="append", nargs=4, default=[], help=argparse.SUPPRESS)
    options = parser.parse_args(argv)
    ci_local.scrub_git_env(os.environ)
    if options.worker:
        return work(Path(options.worker), args, options.follow)
    if options.status:
        return report(Path(options.status.removesuffix(".log").removesuffix(".exit")))
    repo = repo or Path(ci_local.git(Path.cwd(), "rev-parse", "--show-toplevel"))
    branch = ci_local.git(repo, "symbolic-ref", "--short", "-q", "HEAD", check=False)
    if options.status is not None:
        record = newest(repo, branch)
        if not record:
            print(f"no detached push of {branch or 'a detached HEAD'} is recorded")
            return 1
        return report(record)
    if any(a.startswith("--no-v") for a in args):
        print("refused: a push never skips the gate (--no-verify)")
        return 2
    if not args:
        if not branch:
            print("refused: HEAD is detached; name what to push after --")
            return 2
        args = ["-u", "origin", branch]
    if not (repo / "pd2rx" / "hooks" / "pre-push").is_file():  # git would push without any gate
        print(f"refused: {repo} has no pd2rx/hooks/pre-push, so nothing would check the push")
        return 2
    try:
        pinned = pin(repo, args, branch)
    except ValueError as err:
        print(f"refused: {err}")
        return 2
    record = start(repo, pinned[0], branch, pinned[1])
    if state(record)[0] == "lost":
        return report(record)  # the worker did not come up
    print(f"push started: {record}\n  log  {part(record, '.log')}\n  exit {part(record, '.exit')}\n"
          f"  state: python pd2rx/tools/push_detached.py --status \"{record}\"")
    return 0


if __name__ == "__main__":
    sys.exit(main())
