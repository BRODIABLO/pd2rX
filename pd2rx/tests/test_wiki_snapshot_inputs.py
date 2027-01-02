"""A topic that only looks for a file, or lists a folder, depends on it too (BRODIABLO/Diablo#2276).

`test_wiki_builder_needs.SnapshotPaths` records the files the builder opens; this records the other ways in.
"""

import os
import stat
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import content, snapshot  # noqa: E402


def inside(path):
    """`path` below the checkout, in git's form; None for a path outside it."""
    if not isinstance(path, (str, os.PathLike)):
        return None
    path = Path(os.path.abspath(path))
    return path.relative_to(ROOT).as_posix() if path.is_relative_to(ROOT) else None


def unpacked(path):
    return any(path == held or path.startswith(held + "/") for held in snapshot.PATHS)


class SnapshotLooks(unittest.TestCase):
    def test_the_snapshot_holds_every_file_the_builder_looks_for_and_folder_it_lists(self):
        seen, watching, real = set(), True, os.stat

        def look(path, *args, **kwargs):  # pathlib's is_file() and exists() come here
            found = real(path, *args, **kwargs)
            if stat.S_ISREG(found.st_mode):
                seen.add(inside(path))
            return found

        def also(check):  # os.path's checks do not go through os.stat on Windows
            def looked(path):
                found = check(path)
                if found and os.path.splitext(str(path))[1]:
                    seen.add(inside(path))
                return found
            return looked

        def watch(event, args):  # an audit hook cannot be removed, so it is switched off
            if watching and event in ("os.scandir", "os.listdir"):
                seen.add(inside(args[0]))

        sys.addaudithook(watch)
        try:
            with mock.patch("os.stat", look), mock.patch("os.path.isfile", also(os.path.isfile)), \
                    mock.patch("os.path.exists", also(os.path.exists)):
                content.build(ROOT, [])
        finally:
            watching = False
        seen.discard(None)
        self.assertIn("plugin/core-rules/item/alt_skins.cpp", seen)  # the builder only asks is_file() before reading
        self.assertEqual([], sorted(path for path in seen if not unpacked(path)))


if __name__ == "__main__":
    unittest.main()
