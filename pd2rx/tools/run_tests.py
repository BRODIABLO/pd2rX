"""Run the unittest modules of one folder side by side (BRODIABLO/Diablo#2148).

Usage:
    python pd2rx/tools/run_tests.py pd2rx/tests              # every test*.py of the folder, as `unittest discover` finds them
    python pd2rx/tools/run_tests.py tools/tests --jobs 1     # one process at a time

The modules are dealt out to parts of about PART modules; each part is one Python process and JOBS of them run at once.
A part keeps the alphabetical order a single run has, so no module runs after one it used to run before.
A failing part's whole output is printed, and the run ends with one FAIL line for each failing test, or for a part that
died without naming one. Exit codes: 0 = every part passed, 1 = a part failed, 2 = the folder cannot be run this way.
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
import time
import unittest
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

# The CI PC has 8 cores and four runners that can all be in this step at once: two processes each fill it exactly.
# More would only make the jobs, the lanes and a running game take turns, and each process holds its own copy of the
# tables it reads (31 GB shared with all of them).
JOBS = 2
# Small parts keep both processes busy to the end and cost a Python start each (about 0.5 s on the busy PC). Modules of
# one part share what they cache, such as the tables of tools/tests/data_tables.py.
PART = 6
SLOW = 10.0  # seconds from which a passing part is listed with its slowest tests
FAILED = re.compile(r"^(?:FAIL|ERROR|UNEXPECTED SUCCESS): .+$", re.MULTILINE)
RAN = re.compile(r"^Ran (\d+) tests? in", re.MULTILINE)


def modules(folder: Path) -> list[str]:
    """The test modules `unittest discover -s folder` loads. It also enters packages, which this does not."""
    packages = [p.parent.name for p in folder.glob("*/__init__.py")]
    if packages:
        raise ValueError(f"{folder} holds packages ({', '.join(packages)}): unittest discover would search them too")
    found = sorted(p.stem for p in folder.glob("test*.py") if p.stem.isidentifier())
    if not found:
        raise ValueError(f"{folder} holds no test*.py")
    return found


def parts(names: list[str], size: int) -> list[list[str]]:
    """Dealt like cards, not cut in slices: slow modules sit side by side (test_check_*, test_wiki_*)."""
    count = -(-len(names) // size)
    return [names[at::count] for at in range(count)]


def run_part(folder: Path, names: list[str]) -> tuple[list[str], int, str, float]:
    """(names, exit code, output, seconds) of one part in its own process."""
    started = time.monotonic()
    done = subprocess.run([sys.executable, str(Path(__file__).resolve()), str(folder), "--part", *names],
                          stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    output = done.stdout.decode("utf-8", "replace").replace("\r\n", "\n")
    return names, done.returncode, output, time.monotonic() - started


def part(folder: Path, names: list[str]) -> None:
    """What a part's process does: `python -m unittest`, with the import path discovery gives the modules."""
    sys.path[0:1] = [str(folder.resolve()), ""]
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding="utf-8", errors="backslashreplace")
    unittest.main(module=None, argv=["python -m unittest", *names], durations=3)


def run(folder: Path, jobs: int = JOBS, size: int = PART) -> int:
    started, count, failures = time.monotonic(), 0, []
    names = modules(folder)
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        for future in as_completed([pool.submit(run_part, folder, p) for p in parts(names, size)]):
            some, code, output, seconds = future.result()
            ran = RAN.search(output)
            count += int(ran[1]) if ran else 0
            label = ", ".join(some)
            if code:
                failures += FAILED.findall(output) or [f"exit code {code} without a failing test, in {label}"]
                print(f"--- {label} ({seconds:.0f}s) FAILED\n{output}", flush=True)
            elif not ran:  # a process that ends early with code 0 has not run its tests
                failures.append(f"no test result, in {label}")
                print(f"--- {label} ({seconds:.0f}s) FAILED: no test result\n{output}", flush=True)
            else:
                slow = re.findall(r"^(\d+\.\d+)s +(\S+) \((.+)\)$", output, re.MULTILINE) if seconds >= SLOW else []
                print(f"ok  {label}: {ran[1]} tests ({seconds:.0f}s)"
                      + "".join(f"\n      {took}s {where}" for took, _, where in slow), flush=True)
    print(f"Ran {count} tests of {len(names)} modules in {time.monotonic() - started:.0f}s, {jobs} at once", flush=True)
    for line in failures:
        print(line if line.startswith(("FAIL", "ERROR")) else f"FAIL: {line}", flush=True)
    return 1 if failures else 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--jobs", type=int, default=JOBS, help=f"processes at once (default {JOBS})")
    parser.add_argument("--part", nargs="+", help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    if args.part:
        part(args.folder, args.part)  # exits
    try:
        return run(args.folder, args.jobs)
    except ValueError as error:
        print(f"FAIL: {error}", flush=True)
        return 2


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="backslashreplace")
    sys.exit(main())
