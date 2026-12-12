"""Regression coverage for desktop-injected Git configuration in disposable repositories."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import git_fixture
import test_check_customizations

EMPTY_INDEXED_CONFIG = {
    "GIT_CONFIG_COUNT": "1",
    "GIT_CONFIG_KEY_0": "credential.helper",
    "GIT_CONFIG_VALUE_0": "",
}


class GitFixtureTests(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt", "Windows drops empty assignments from the inherited process environment")
    def test_register_fixture_handles_an_empty_indexed_value(self):
        case = test_check_customizations.CheckCustomizations("test_clean_tree_passes")
        self.addCleanup(case.doCleanups)
        with mock.patch.dict(os.environ, EMPTY_INDEXED_CONFIG):
            self.assertEqual(os.environ["GIT_CONFIG_VALUE_0"], "")
            try:
                case.debug()
            except subprocess.CalledProcessError as error:
                self.fail(error.stderr.decode("utf-8", errors="replace"))
            self.assertEqual(os.environ["GIT_CONFIG_VALUE_0"], "")

    def test_fixture_env_preserves_other_settings_and_the_caller(self):
        caller = {
            **EMPTY_INDEXED_CONFIG,
            "GIT_CONFIG_PARAMETERS": "'credential.helper=desktop'",
            "GIT_CONFIG_GLOBAL": "caller.gitconfig",
            "GIT_SSH_COMMAND": "fixture-ssh",
        }
        snapshot = dict(caller)
        with mock.patch.object(git_fixture.os, "environ", caller):
            env = git_fixture.sanitized_env()
            self.assertEqual(caller, snapshot)
            self.assertEqual(env, {name: value for name, value in snapshot.items() if name not in {
                "GIT_CONFIG_COUNT", "GIT_CONFIG_KEY_0", "GIT_CONFIG_VALUE_0", "GIT_CONFIG_PARAMETERS",
            }})

    def test_fixture_owned_redirect_reaches_the_bare_repository(self):
        with tempfile.TemporaryDirectory() as area, mock.patch.dict(os.environ, EMPTY_INDEXED_CONFIG):
            bare = Path(area) / "bare.git"
            git_fixture.run(["git", "init", "-q", "--bare", str(bare)], check=True, capture_output=True)
            source = (Path(area) / "missing.git").as_uri()
            env = git_fixture.sanitized_env(
                GIT_CONFIG_COUNT="1",
                GIT_CONFIG_KEY_0=f"url.{bare.as_posix()}.insteadOf",
                GIT_CONFIG_VALUE_0=source,
            )
            result = git_fixture.run(["git", "ls-remote", source], env=env, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
