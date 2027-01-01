"""Read the imported PD2 wiki text at one pinned commit of a pd2rX-wiki checkout."""

import functools
import json
import re
import subprocess

import git_blobs


def _read(checkout, pin):
    """{path: bytes} of every file of the commit, read with two Git processes: two a page took most of a build."""
    listed = subprocess.run(["git", "-C", checkout, "ls-tree", "-r", "-z", "--name-only", f"{pin}^{{commit}}"], capture_output=True)
    if listed.returncode:
        raise SystemExit(f"wiki text: {checkout} does not have the pinned commit {pin}; fetch it and run again")
    return git_blobs.read(checkout, pin, [name for name in listed.stdout.decode("utf-8").split("\0") if name])


_read_once = functools.cache(_read)  # for a full commit id only: what it names never changes


def committed(checkout, pin, path, missing):
    """The text of `path` as committed at `pin`; the checkout's working files are never read."""
    read = _read_once if re.fullmatch(r"[0-9a-f]{40}", pin) else _read
    raw = read(str(checkout), pin).get(path)
    if raw is None:
        raise SystemExit(f"wiki text: the pinned commit {pin} has no {missing}")
    return raw.decode("utf-8").replace("\r\n", "\n")


def page(checkout, pin, title):
    """The page's wikitext."""
    name = title.replace(" ", "_").replace(":", "__")
    return committed(checkout, pin, f"pages/{name}.wiki", f"page named {title}")


def origins(checkout, pin):
    """{page title: {url, revision, changed}} of every imported page."""
    index = json.loads(committed(checkout, pin, "index.json", "index.json"))
    return {title: {"url": e["source"], "revision": e["revision"], "changed": e["changed"][:10]}
            for title, e in index.items()}


def sections(text, level):
    """{heading: body} for the headings of exactly `level`; a body ends at the next heading of that level or above."""
    mark = "=" * level
    pattern = rf"^{mark}(?!=)\s*(.+?)\s*{mark}[ \t]*\n(.*?)(?=^={{1,{level}}}(?!=)|\Z)"
    return {m[1]: m[2] for m in re.finditer(pattern, text, re.M | re.S)}
