"""Keep desktop-injected Git configuration out of disposable repositories."""
import os
import subprocess
import sys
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


def isolate_tool(testcase, tool):
    """Give one tool under test the same Git launcher as its disposable repository."""
    testcase.enterContext(mock.patch.object(tool, "subprocess", SimpleNamespace(run=run)))
