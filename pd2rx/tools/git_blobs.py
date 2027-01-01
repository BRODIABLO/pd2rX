"""Read many files of one commit with one `git cat-file --batch`.

A `git show` per file costs a process each: 0.05 s on a quiet Windows PC and about 0.3 s on a busy one, which made
`check_changelog.py` take one to five minutes of every CI run (BRODIABLO/Diablo#2148).
"""

from __future__ import annotations

import subprocess
from collections.abc import Callable, Iterable
from pathlib import Path


def read(repo: Path, ref: str, paths: Iterable[str], run: Callable = subprocess.run) -> dict[str, bytes | None]:
    """{path: its bytes at `ref`}, None for a path that is no file there. Raises when git itself fails, so a broken
    clone is not read as "no such file". `run` is the caller's `subprocess.run` (the tests replace it)."""
    paths = list(dict.fromkeys(paths))
    if not paths:
        return {}
    if any("\n" in path for path in paths):  # the protocol is one name a line
        raise ValueError("git cat-file --batch cannot read a path that holds a line break")
    out = run(["git", "-C", str(repo), "cat-file", "--batch"], capture_output=True, check=True,
              input="".join(f"{ref}:{path}\n" for path in paths).encode("utf-8")).stdout
    found, at = {}, 0
    for path in paths:
        end = out.index(b"\n", at)
        header, at = out[at:end], end + 1
        if header.endswith(b" missing"):
            found[path] = None
            continue
        _, kind, size = header.rsplit(b" ", 2)  # "<object id> <type> <size>", then the content and a line break
        found[path] = out[at:at + int(size)] if kind == b"blob" else None
        at += int(size) + 1
    return found
