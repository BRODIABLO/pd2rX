"""Follow the PD2 wiki: put its changed pages in a pd2rX-wiki pull request, then move pd2rX's pin (BRODIABLO/Diablo#2079).

    python pd2rx/tools/wiki_updates.py switch              print on=true or on=false, for the workflow
    python pd2rx/tools/wiki_updates.py run --wiki CHECKOUT

pd2rx/docs/wiki-updates.md has the rules. `pd2rx/wiki/updates.json` holds the switch; while it is off, `run` returns
before any request, `git` or `gh` call. Everything is downloaded before anything is written.
"""

import argparse
import gzip
import http.client
import json
import os
import re
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from pathlib import Path
from urllib.parse import quote, unquote, urlencode, urlsplit
from xml.etree import ElementTree

from wiki import content, site

ROOT = Path(__file__).resolve().parents[2]
BRANCH = "updates/pd2-wiki"
HOLD_LABEL = "wiki-updates-hold"
STATE = "sitemap.json"  # in the wiki repository: the sitemap time of every page when it was last fetched
NOTES, MAIN, SIDEBAR = "Patch Notes", "Main Page", "MediaWiki:Sidebar"
BATCH = 20
LIMIT = 20 * 1024 * 1024
BOT = ("-c", "user.name=github-actions[bot]",
       "-c", "user.email=41898282+github-actions[bot]@users.noreply.github.com")

# What the first import left out (pd2rX-wiki's README): a new page of these kinds is not fetched either.
OUT = {"Guilds", "Low Level Dueling", "PvP Changes", "Support FAQ", "Bugs", "Rules", "To Do", "Riddle",
       "GfMfAssassinGuide", "TenacityZealAssassin", "ShadowWhirlwindAssassin"}
OUT_PATTERN = re.compile(r"^Guide:|^Starter |^Necromancer .*Guide$|^[HGJ]h?[ghj]+$|[^\x00-\x7f]", re.I)


class DownloadError(Exception):
    """The wiki could not be read completely; nothing is written."""


class NoRedirects(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args):
        return None


def fetch(url, agent):
    """(status, body) of one GET. A redirect is not followed: it would skip the robots and host checks."""
    request = urllib.request.Request(url, headers={"User-Agent": agent, "Accept-Encoding": "identity"})
    try:
        with urllib.request.build_opener(NoRedirects).open(request, timeout=60) as response:
            body = response.read(LIMIT + 1)
            expected = response.headers.get("Content-Length")
            if len(body) > LIMIT or (expected is not None and len(body) != int(expected)):
                raise DownloadError(f"{url}: the answer is cut short or too large")
            return response.status, body
    except urllib.error.HTTPError as error:
        return error.code, b""
    except (OSError, http.client.HTTPException, ValueError) as error:
        raise DownloadError(f"{url}: {error}") from error


class Robots:
    """robots.txt as RFC 9309 reads it: our group or `*`, `*` and `$` in paths, the longest match wins."""

    def __init__(self, text, agent):
        groups, agents, rules = {}, [], False
        for line in text.splitlines():
            key, _, value = line.split("#", 1)[0].partition(":")
            key, value = key.strip().lower(), value.strip()
            if key == "user-agent":
                if rules:
                    agents, rules = [], False
                agents.append(value.lower())
                groups.setdefault(value.lower(), [])
            elif key in ("allow", "disallow", "crawl-delay"):
                rules = True
                for name in agents:
                    groups[name].append((key, value))
        token = agent.split("/")[0].lower()
        self.rules = groups.get(token, groups.get("*", []))

    def delay(self):
        return max((float(v) for k, v in self.rules if k == "crawl-delay" and re.fullmatch(r"\d+(\.\d+)?", v)),
                   default=0)

    def allows(self, url):
        parts = urlsplit(url)
        path = unquote(parts.path or "/") + (f"?{unquote(parts.query)}" if parts.query else "")
        best = (0, True)
        for key, value in self.rules:
            if key == "crawl-delay" or not value:
                continue
            value = unquote(value)
            pattern = ".*".join(map(re.escape, value.rstrip("$").split("*"))) + ("$" if value.endswith("$") else "")
            if re.match(pattern, path):
                best = max(best, (len(value), key == "allow"))
        return best[1]


class Wiki:
    """The requests the job may make, each checked against robots.txt and spaced out."""

    def __init__(self, settings, http, sleep):
        self.settings, self.http, self.sleep = settings, http, sleep
        self.robots = Robots(self.get(settings["wiki"] + "/robots.txt", checked=False).decode("utf-8", "replace"),
                             settings["user_agent"])

    def get(self, url, checked=True):
        if urlsplit(url)[:2] != urlsplit(self.settings["wiki"])[:2]:
            raise DownloadError(f"{url} is not on {self.settings['wiki']}")
        if checked:
            if not self.robots.allows(url):
                raise DownloadError(f"robots.txt does not allow {url}")
            self.sleep(max(self.settings["delay_seconds"], self.robots.delay()))
        status, body = self.http(url, self.settings["user_agent"])
        if status != 200:
            raise DownloadError(f"{url}: HTTP {status}")
        return body

    def xml(self, url):
        body = self.get(url)
        try:
            if body[:2] == b"\x1f\x8b":
                body = gzip.decompress(body)
            root = ElementTree.fromstring(body)
        except (OSError, EOFError, ElementTree.ParseError) as error:
            raise DownloadError(f"{url}: not a sitemap ({error})") from error
        entries = [{child.tag.rsplit("}", 1)[-1]: (child.text or "").strip() for child in node} for node in root]
        return root.tag.rsplit("}", 1)[-1], entries

    def sitemap(self):
        """{page title: (url, lastmod)}."""
        kind, entries = self.xml(self.settings["sitemap"])
        if kind == "sitemapindex":
            entries = [page for part in entries for page in self.xml(part.get("loc", ""))[1]]
        pages = {}
        for entry in entries:
            url, changed = entry.get("loc", ""), entry.get("lastmod", "")
            if "/wiki/" not in url or not changed:
                raise DownloadError(f"sitemap entry without a page address or time: {entry}")
            pages[title_of(url)] = (url, changed)
        if not pages:
            raise DownloadError("the sitemap lists no page")
        return pages

    def pages(self, titles):
        """{title: {text, revision, changed}}; a page the wiki no longer has is left out."""
        found = {}
        for at in range(0, len(titles), BATCH):
            query = {"action": "query", "prop": "revisions", "rvprop": "ids|timestamp|content", "rvslots": "main",
                     "format": "json", "formatversion": "2", "maxlag": "5", "titles": "|".join(titles[at:at + BATCH])}
            url = f"{self.settings['api']}?{urlencode(query)}"
            try:
                answer = json.loads(self.get(url))
                if "error" in answer or "continue" in answer:
                    raise DownloadError(f"the wiki did not answer in full: {answer.get('error', 'continue')}")
                renamed = {n["to"]: n["from"] for n in answer["query"].get("normalized", [])}
                for page in answer["query"]["pages"]:
                    if page.get("missing"):
                        continue
                    revision = page["revisions"][0]
                    text = revision["slots"]["main"]["content"].replace("\r\n", "\n").rstrip("\n") + "\n"
                    if not text.strip():
                        raise DownloadError(f"{page['title']}: the wiki sent an empty page")
                    found[renamed.get(page["title"], page["title"])] = {
                        "text": text, "revision": revision["revid"], "changed": revision["timestamp"]}
            except (ValueError, KeyError, IndexError, TypeError) as error:
                raise DownloadError(f"unreadable answer from the wiki: {error!r}") from error
        return found


def title_of(url):
    return unquote(url.split("/wiki/", 1)[1]).replace("_", " ")


def wanted(title):
    """Whether a page the import does not have yet belongs in it."""
    if title in OUT or OUT_PATTERN.search(title) or re.search(r"/[a-z]{2,3}(-[a-z]+)?$", title):
        return False
    return ":" not in title or title.startswith("Patch:")


def file_of(title):
    """The new page's file, or None when the title is not safe as a file name."""
    name = title.replace(":", "__").replace(" ", "_")
    return None if re.search(r'[<>:"\\|?*/\x00-\x1f]|^\.', name) else f"pages/{name}.wiki"


def seasons(notes):
    """The season numbers MediaWiki "Patch Notes" transcludes."""
    found = sorted({int(n) for n in re.findall(r"\{\{:Patch:Season[ _](\d+)\s*\}\}", notes)})
    if not found:
        raise DownloadError(f"{NOTES} names no season page; the patch version cannot be read")
    return found


def newest_patch(season, text):
    """(season, patch) of a season page; patch 0 before the first in-season patch."""
    patches = [0]
    for heading in re.findall(r"^=+\s*(.*?)\s*=+[ \t]*$", text, re.M):
        numbered = re.fullmatch(rf"Season {season} Patch #?(\d+)\b.*", heading, re.I)
        if numbered:
            patches.append(int(numbered[1]))
        elif re.search(r"hot ?fix|\bpatch\b(?! notes)", heading, re.I):
            raise DownloadError(f"Patch:Season {season} has a patch heading the job cannot read: {heading}")
    return season, max(patches)


def read_json(path, missing=None):
    if missing is not None and not path.exists():
        return missing
    return json.loads(path.read_text(encoding="utf-8"))


def write_json(path, data):
    text = json.dumps(data, indent=1, ensure_ascii=False, sort_keys=True) + "\n"
    path.write_text(text, encoding="utf-8", newline="\n")


def git(checkout, *args, check=True):
    result = subprocess.run(["git", "-C", str(checkout), *args], capture_output=True, text=True, encoding="utf-8")
    if check and result.returncode:
        raise SystemExit(f"git {' '.join(args[:3])} failed ({result.returncode}):\n{result.stderr.strip()}")
    return result


class GitHub:
    """Every call that changes something outside this machine. `gh` reads GH_TOKEN."""

    def gh(self, *args):
        result = subprocess.run(["gh", *args], capture_output=True, text=True, encoding="utf-8")
        if result.returncode:
            raise SystemExit(f"gh {' '.join(args[:2])} failed ({result.returncode}):\n{result.stderr.strip()}")
        return result.stdout.strip()

    def push(self, checkout, branch, force):
        git(checkout, "push", "--quiet", *(["--force-with-lease"] if force else []), "origin",
            f"HEAD:refs/heads/{branch}")

    def open_pr(self, repo, branch):
        found = json.loads(self.gh("pr", "list", "--repo", repo, "--head", branch, "--state", "open", "--json",
                                   "number,isCrossRepository") or "[]")
        return next((pr["number"] for pr in found if not pr["isCrossRepository"]), None)

    def create_pr(self, repo, branch, title, body):
        url = self.gh("pr", "create", "--repo", repo, "--base", "main", "--head", branch, "--title", title,
                      "--body", body)
        return int(url.splitlines()[-1].rsplit("/", 1)[1])

    def edit_pr(self, repo, number, body):
        self.gh("pr", "edit", str(number), "--repo", repo, "--body", body)

    def checks(self, repo, number, head):
        """The states of the checks on `head`; empty when it has none, pending while the pull request is elsewhere."""
        rollup = json.loads(self.gh("pr", "view", str(number), "--repo", repo, "--json",
                                    "headRefOid,statusCheckRollup"))
        if rollup["headRefOid"] != head:  # just after a push GitHub can still show the old head's green checks
            return ["PENDING"]
        return [check.get("conclusion") or check.get("state") or "PENDING" for check in rollup["statusCheckRollup"]]

    def merge(self, repo, number, head):
        self.gh("pr", "merge", str(number), "--repo", repo, "--squash", "--delete-branch", "--match-head-commit", head)
        merged = json.loads(self.gh("pr", "view", str(number), "--repo", repo, "--json", "mergeCommit"))
        return merged["mergeCommit"]["oid"]

    def issue_bodies(self, repo):
        found = self.gh("issue", "list", "--repo", repo, "--state", "all", "--label", HOLD_LABEL, "--limit", "100",
                        "--json", "body")
        return [issue["body"] for issue in json.loads(found or "[]")]

    def create_issue(self, repo, title, body):
        self.gh("label", "create", HOLD_LABEL, "--repo", repo, "--color", "d93f0b", "--force")
        self.gh("issue", "create", "--repo", repo, "--title", title, "--label", HOLD_LABEL, "--body", body)


def hold(hub, settings, reason):
    """Text updates stop; one issue per recorded baseline says why."""
    baseline, repo = settings["baseline"], settings["repo"]
    marker = f"<!-- wiki-updates-hold: season {baseline['season']} patch {baseline['patch']} -->"
    print(f"held: {reason}")
    if not any(marker in body for body in hub.issue_bodies(repo)):
        hub.create_issue(repo, "Wiki text updates are held at the PD2 baseline",
                         f"{reason}\n\nNo PD2 wiki text is imported until the baseline in `pd2rx/wiki/updates.json` "
                         f"covers it (`pd2rx/docs/wiki-updates.md`).\n\n{marker}")
    return 0


def download(client, settings, wiki):
    """(hold reason, fetched pages, sitemap times to record). Reads the checkout, writes nothing."""
    index = read_json(wiki / "index.json")
    state = read_json(wiki / STATE, {})
    listed = client.sitemap()
    changed = []
    for title, (_, stamp) in listed.items():
        seen = state.get(title) or index.get(title, {}).get("changed", "")
        if stamp > seen and (title in index or wanted(title)):
            changed.append(title)
    if MAIN in changed and SIDEBAR in index:  # the sitemap does not list the menu page
        changed.append(SIDEBAR)
    if not changed:
        return None, {}, {}
    # The patch version first, so that a held run asks for nothing else.
    fetched = client.pages([NOTES])
    if NOTES not in fetched:
        raise DownloadError(f"the wiki has no {NOTES} page; the patch version cannot be read")
    numbers = seasons(fetched[NOTES]["text"])
    latest = f"Patch:Season {numbers[-1]}"
    fetched.update(client.pages([latest]))
    if latest not in fetched:
        raise DownloadError(f"the wiki has no {latest} page")
    newest = newest_patch(numbers[-1], fetched[latest]["text"])
    baseline = settings["baseline"]
    if newest > (baseline["season"], baseline["patch"]):
        return (f"The PD2 wiki's patch notes are at Season {newest[0]} patch {newest[1]}; pd2rX's PD2 baseline is "
                f"Season {baseline['season']} patch {baseline['patch']}."), {}, {}
    # Season pages are not in the sitemap; a change to one of them changes "Patch Notes".
    earlier = [f"Patch:Season {n}" for n in numbers[:-1]] if NOTES in changed else []
    others = [t for t in dict.fromkeys(earlier + changed) if t not in fetched]
    fetched.update(client.pages(others))
    return None, fetched, {title: listed[title][1] for title in changed if title in listed and title in fetched}


def apply(wiki, settings, fetched, times):
    """Write the fetched pages into the checkout, in the importer's formats."""
    index = read_json(wiki / "index.json")
    redirects = read_json(wiki / "redirects.json", {})
    for title, page in fetched.items():
        target = re.match(r"\s*#redirect\s*\[\[:?([^\]|]+)", page["text"], re.I)
        if title not in index:
            if target:
                if target[1].split("#")[0].replace("_", " ").strip() in index:
                    redirects[title] = target[1].strip()
                continue
            if not (wanted(title) and file_of(title)):
                print(f"left out: {title}")
                continue
            source = f"{settings['wiki']}/wiki/{quote(title.replace(' ', '_'), safe=':/()&' + chr(39) + ',+-')}"
            index[title] = {"file": file_of(title), "source": source}
        path = (wiki / index[title]["file"]).resolve()
        if not path.is_relative_to((wiki / "pages").resolve()):
            raise SystemExit(f"index.json puts {title} outside pages/")
        path.parent.mkdir(exist_ok=True)
        path.write_text(page["text"], encoding="utf-8", newline="\n")
        index[title].update(revision=page["revision"], changed=page["changed"])
    write_json(wiki / "index.json", index)
    write_json(wiki / "redirects.json", redirects)
    write_json(wiki / STATE, {**read_json(wiki / STATE, {}), **times})


def problems(root, tables, wiki, head):
    """Why the text at `head` must wait for a person; empty when it builds and every correction still applies."""
    try:
        entries = content.load_corrections(root / "pd2rx/wiki/corrections.json")
        built, report = content.build(tables, entries, wiki, head)
        with tempfile.TemporaryDirectory() as out:
            site.write(json.loads(json.dumps(built)), tables, Path(out) / "site")
    except (Exception, SystemExit) as error:
        return [f"the wiki does not build: {type(error).__name__}: {error}"]
    return [f"correction flagged: {line}" for line in report["flagged"]]


def shrunk(wiki):
    """Pages that lost more than half their text against the wiki repository's main: blanked or vandalised."""
    changed = git(wiki, "diff", "--name-only", "--diff-filter=M", "origin/main", "HEAD", "--", "pages").stdout.split("\n")
    size = lambda ref, path: int(git(wiki, "cat-file", "-s", f"{ref}:{path}").stdout)  # noqa: E731
    return [f"`{p}` lost more than half its text" for p in changed
            if p and size("HEAD", p) * 2 < size("origin/main", p)]


def move_pin(hub, root, tables, wiki, sha):
    """Point main at the wiki text `sha`, checked against main as it is now; a push that main outran fails."""
    git(wiki, "fetch", "--quiet", "origin")
    git(root, *BOT, "pull", "--quiet", "--rebase", "origin", "main")
    pin = root / "pd2rx/wiki/pin.txt"
    if pin.read_text(encoding="utf-8").strip() == sha:
        print("nothing to update")
        return
    waiting = problems(root, tables, wiki, sha)
    if waiting:
        print("the pin stays:", *waiting, sep="\n  ")
        return
    pin.write_text(sha + "\n", encoding="utf-8", newline="\n")
    git(root, "add", "pd2rx/wiki/pin.txt")
    git(root, *BOT, "commit", "--quiet", "-m", f"chore(wiki): move the PD2 wiki text pin to {sha[:12]}",
        "-m", "Changelog: none")
    hub.push(root, "main", force=False)
    print(f"pin moved to {sha}")


def update(root, wiki, hub, http=fetch, sleep=time.sleep, tables=None):
    """One daily run. 0: done, held or waiting for a person; 1: the download failed and nothing changed."""
    root, wiki = Path(root), Path(wiki).resolve()
    settings = read_json(root / "pd2rx/wiki/updates.json")
    if settings.get("enabled") is not True:
        print("wiki updates are off (pd2rx/wiki/updates.json)")
        return 0

    baseline = read_json(root / "pd2-baseline.json")["dlls"]["ProjectDiablo.dll"]
    if baseline != settings["baseline"]["dll_sha256"]:
        return hold(hub, settings, "pd2rX's PD2 baseline moved (pd2-baseline.json). Record the season and patch of "
                                   "the new baseline, and its ProjectDiablo.dll hash, in pd2rx/wiki/updates.json.")
    repo = settings["wiki_repo"]
    git(wiki, "fetch", "--quiet", "--prune", "origin")
    number = hub.open_pr(repo, BRANCH)
    git(wiki, "switch", "--quiet", "--no-track", "-C", BRANCH, f"origin/{BRANCH}" if number else "origin/main")
    if number:
        git(wiki, *BOT, "merge", "--quiet", "--no-edit", "origin/main")

    try:
        reason, fetched, times = download(Wiki(settings, http, sleep), settings, wiki)
    except DownloadError as error:
        print(f"download failed, nothing changed: {error}")
        return 1
    if reason:
        return hold(hub, settings, reason)

    if fetched:
        apply(wiki, settings, fetched, times)
        git(wiki, "add", "-A")
    changed = bool(fetched) and git(wiki, "diff", "--cached", "--quiet", check=False).returncode != 0
    if changed:
        git(wiki, *BOT, "commit", "--quiet", "-m", "update: PD2 wiki pages")

    tables = Path(tables or root)
    head = git(wiki, "rev-parse", "HEAD").stdout.strip()
    main = git(wiki, "rev-parse", "origin/main").stdout.strip()
    if not (changed or number):
        # A person merged the pull request, or an earlier run stopped before it moved the pin.
        move_pin(hub, root, tables, wiki, main)
        return 0

    waiting = problems(root, tables, wiki, head) + shrunk(wiki)
    pages = git(wiki, "diff", "--name-only", "origin/main", "HEAD", "--", "pages").stdout.split()
    listed = "\n".join(f"- `{path}`" for path in pages) or "No page text changed; only the sitemap times."
    body = f"New text from the PD2 wiki, fetched by pd2rX's `wiki-updates` workflow.\n\n{listed}\n"
    if waiting:
        body += "\nWaits for a person:\n" + "\n".join(f"- {line}" for line in waiting) + "\n"
    # Also a merge of main alone: the pull request must hold the commit that is checked and merged.
    if not number or head != git(wiki, "rev-parse", f"origin/{BRANCH}").stdout.strip():
        hub.push(wiki, BRANCH, force=not number)
    if number:
        hub.edit_pr(repo, number, body)
    else:
        number = hub.create_pr(repo, BRANCH, "update: PD2 wiki pages", body)
    if waiting:
        print(f"pull request {number} waits for a person:", *waiting, sep="\n  ")
        return 0
    states = hub.checks(repo, number, head)
    # With workflows in the wiki repository, no check yet means not reported yet.
    if (not states and (wiki / ".github/workflows").exists()) or any(
            state not in ("SUCCESS", "NEUTRAL", "SKIPPED") for state in states):
        print(f"pull request {number} waits for its checks: {states}")
        return 0
    move_pin(hub, root, tables, wiki, hub.merge(repo, number, head))
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("command", choices=["switch", "run"])
    parser.add_argument("--wiki", type=Path, help="pd2rX-wiki checkout with its origin remote")
    parser.add_argument("--root", type=Path, default=ROOT, help="pd2rX checkout on main (default: this one)")
    args = parser.parse_args(argv)
    settings = read_json(args.root / "pd2rx/wiki/updates.json")
    if args.command == "switch":
        print(f"on={'true' if settings.get('enabled') is True else 'false'}")
        return 0
    if not args.wiki:
        parser.error("run needs --wiki")
    os.environ.setdefault("GIT_TERMINAL_PROMPT", "0")
    return update(args.root, args.wiki, GitHub())


if __name__ == "__main__":
    sys.exit(main())
