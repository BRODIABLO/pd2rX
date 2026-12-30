"""Read the imported PD2 wiki text at one pinned commit of a pd2rX-wiki checkout."""

import json
import re
import subprocess


def committed(checkout, pin, path, missing):
    """The text of `path` as committed at `pin`; the checkout's working files are never read."""

    def git(*args):
        return subprocess.run(["git", "-C", str(checkout), *args], capture_output=True)

    if git("cat-file", "-e", f"{pin}^{{commit}}").returncode:
        raise SystemExit(f"wiki text: {checkout} does not have the pinned commit {pin}; fetch it and run again")
    result = git("show", f"{pin}:{path}")
    if result.returncode:
        raise SystemExit(f"wiki text: the pinned commit {pin} has no {missing}")
    return result.stdout.decode("utf-8").replace("\r\n", "\n")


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
