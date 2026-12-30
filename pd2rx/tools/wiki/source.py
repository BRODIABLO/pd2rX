"""Read the imported PD2 wiki text at one pinned commit of a pd2rX-wiki checkout."""

import re
import subprocess


def page(checkout, pin, title):
    """The page's wikitext as committed at `pin`; the checkout's working files are never read."""

    def git(*args):
        return subprocess.run(["git", "-C", str(checkout), *args], capture_output=True)

    if git("cat-file", "-e", f"{pin}^{{commit}}").returncode:
        raise SystemExit(f"wiki text: {checkout} does not have the pinned commit {pin}; fetch it and run again")
    result = git("show", f"{pin}:pages/{title.replace(' ', '_')}.wiki")
    if result.returncode:
        raise SystemExit(f"wiki text: the pinned commit {pin} has no page named {title}")
    return result.stdout.decode("utf-8").replace("\r\n", "\n")


def sections(text, level):
    """{heading: body} for the headings of exactly `level`; a body ends at the next heading of that level or above."""
    mark = "=" * level
    pattern = rf"^{mark}(?!=)\s*(.+?)\s*{mark}[ \t]*\n(.*?)(?=^={{1,{level}}}(?!=)|\Z)"
    return {m[1]: m[2] for m in re.finditer(pattern, text, re.M | re.S)}
