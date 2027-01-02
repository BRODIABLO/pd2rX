"""Keep desktop-injected Git configuration out of disposable repositories."""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from ci_local import fixture_environment  # noqa: E402


def sanitized_env(**overrides):
    """Copy the environment for fixture Git, then apply any fixture-owned settings."""
    env = fixture_environment(os.environ)
    env.update(overrides)
    return env


def run(args, *, env=None, **kwargs):
    """Run a fixture command with explicit child-only environment isolation."""
    return subprocess.run(args, env=sanitized_env() if env is None else env, **kwargs)


_seeds = {}


def seeded(key, build, into):
    """Fill the empty folder `into` with what `build(folder)` makes, such as a repository with its first commits.

    `build` runs once a process, every later call copies its result: a test's own init, config, add and commit are six
    or more Git processes, which was most of the register tests' time (BRODIABLO/Diablo#2148). `build` must give the
    same files each time and store no absolute path, as the copy lives elsewhere. Returns what `build` returned."""
    if key not in _seeds:
        folder = tempfile.TemporaryDirectory(prefix="git-seed-")  # removed when the process ends
        _seeds[key] = folder, build(Path(folder.name))
    folder, result = _seeds[key]
    shutil.copytree(folder.name, into, dirs_exist_ok=True)
    return result


def isolate_tool(testcase, tool):
    """Give one tool under test the same Git launcher as its disposable repository."""
    testcase.enterContext(mock.patch.object(tool, "subprocess", SimpleNamespace(run=run)))
