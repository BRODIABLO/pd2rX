"""Tests for pd2rx/tools/git_blobs.py. Run: python -m unittest discover -s pd2rx/tests"""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import git_fixture

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import git_blobs  # noqa: E402


class Read(unittest.TestCase):
    def test_bytes_missing_files_folders_and_odd_names(self):
        files = {"a.txt": b"one\r\ntwo\n", "empty": b"", "folder/with space.bin": bytes(range(256)) + b"x missing\n",
                 "caf" + chr(0xE9) + ".md": b"accent"}
        with tempfile.TemporaryDirectory() as temp:
            repo = Path(temp)

            def git(*args):
                git_fixture.run(["git", "-C", temp, "-c", "user.name=t", "-c", "user.email=t@t", "-c", "core.autocrlf=false",
                                 *args], check=True, capture_output=True)
            for name, data in files.items():
                (repo / name).parent.mkdir(exist_ok=True)
                (repo / name).write_bytes(data)
            git("init", "-q")
            git("add", "-A")
            git("commit", "-q", "-m", "x")
            asked = ["not there", *files, "folder", "a.txt"]
            self.assertEqual(git_blobs.read(repo, "HEAD", asked, git_fixture.run), {"not there": None, "folder": None, **files})
            self.assertEqual(git_blobs.read(repo, "no-such-ref", ["a.txt"], git_fixture.run), {"a.txt": None})
            self.assertEqual(git_blobs.read(repo, "HEAD", []), {})
            with self.assertRaises(ValueError):
                git_blobs.read(repo, "HEAD", ["a\nb"])

    def test_a_folder_that_is_no_repository_raises(self):
        with tempfile.TemporaryDirectory() as temp, self.assertRaises(subprocess.CalledProcessError):
            git_blobs.read(Path(temp) / "gone", "HEAD", ["a"], git_fixture.run)


if __name__ == "__main__":
    unittest.main()
