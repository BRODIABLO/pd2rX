"""The daily PD2 wiki job, replayed from saved and invented pages (BRODIABLO/Diablo#2079).

No request leaves the machine: the wiki is a fake HTTP function, GitHub a fake over two local bare repositories.
"""

import codecs
import gzip
import io
import json
import os
import shutil
import struct
import sys
import tempfile
import threading
import unittest
import unittest.mock
from contextlib import redirect_stdout
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, quote, urlsplit

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import wiki_updates  # noqa: E402
from git_fixture import isolate_tool, run, seeded  # noqa: E402
from wiki import corrections, source  # noqa: E402

FIXTURES = ROOT / "pd2rx/tests/fixtures"
SAVED, PAGES = FIXTURES / "wiki_updates", FIXTURES / "wiki"
HOST = "https://wiki.example"
OLD, NEW = "2026-01-02T03:04:05Z", "2026-02-02T00:00:00Z"
ELEMENTAL = (PAGES / "Elemental_Skills.wiki").read_text(encoding="utf-8")


def git(folder, *args):
    command = ["git", "-C", str(folder), "-c", "user.name=t", "-c", "user.email=t@t", "-c", "core.autocrlf=false", *args]
    return run(command, check=True, capture_output=True, text=True, encoding="utf-8").stdout.strip()


def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")


def repository(folder, name, files):
    """A clone named `name` of a bare origin that holds `files`."""
    bare, work = folder / f"{name}.git", folder / name
    run(["git", "init", "-q", "--bare", "-b", "main", str(bare)], check=True)
    run(["git", "clone", "-q", str(bare), str(work)], check=True, capture_output=True)
    for key, value in (("user.name", "t"), ("user.email", "t@t"), ("core.autocrlf", "false")):
        git(work, "config", key, value)
    for path, text in files.items():
        write(work / path, text)
    git(work, "add", "-A")
    git(work, "commit", "-q", "-m", "start")
    git(work, "push", "-q", "origin", "HEAD:main")
    git(work, "branch", "-q", "--set-upstream-to=origin/main")
    git(work, "remote", "set-url", "origin", f"../{name}.git")  # no absolute path: git_fixture.seeded copies both
    return bare, work


class FakeWiki:
    def __init__(self, pages):
        self.pages = {title: (text, 100) for title, text in pages.items()}
        self.times = {title: OLD for title in pages if title not in ("MediaWiki:Sidebar", "Patch:Season 14",
                                                                    "Patch:Season 13")}
        self.requests, self.broken, self.robots = [], None, (SAVED / "robots.txt").read_text(encoding="utf-8")

    def edit(self, title, text, listed=None):
        self.pages[title] = (text, 101)
        listed = listed or title
        self.times[listed] = NEW

    def asked(self):
        """The page titles asked of the API."""
        return [t for url in self.requests if "/w/api.php" in url
                for t in parse_qs(urlsplit(url).query)["titles"][0].split("|")]

    def __call__(self, url, agent):
        self.requests.append(url)
        if self.broken and self.broken[0](url):
            if isinstance(self.broken[1], Exception):
                raise self.broken[1]
            return self.broken[1]
        path = urlsplit(url).path
        if path == "/robots.txt":
            return 200, self.robots.encode()
        if path == "/sitemap-index.xml":
            return 200, f"<sitemapindex><sitemap><loc>{HOST}/sitemap-0.xml.gz</loc></sitemap></sitemapindex>".encode()
        if path == "/sitemap-0.xml.gz":
            urls = "".join(f"<url><loc>{HOST}/wiki/{quote(t.replace(' ', '_'), safe=':')}</loc><lastmod>{when}</lastmod></url>"
                           for t, when in self.times.items())
            return 200, gzip.compress(f'<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">{urls}</urlset>'.encode())
        titles = parse_qs(urlsplit(url).query)["titles"][0].split("|")
        found = [{"title": t, "revisions": [{"revid": self.pages[t][1], "timestamp": NEW,
                                             "slots": {"main": {"content": self.pages[t][0]}}}]}
                 if t in self.pages else {"title": t, "missing": True} for t in titles]
        return 200, json.dumps({"query": {"pages": found}}).encode()


class FakeGitHub(wiki_updates.GitHub):
    """Pushes go to the local bare repositories; pull requests and issues are kept here."""

    def __init__(self, folder):
        self.folder, self.prs, self.issues, self.pushes, self.merges, self.states = folder, {}, [], [], [], []

    def gh(self, *args):
        raise AssertionError(f"gh {args}")

    def push(self, checkout, branch, force):
        self.pushes.append((Path(checkout).name, branch))
        git(checkout, "push", "-q", *(["-f"] if force else []), "origin", f"HEAD:refs/heads/{branch}")

    def open_pr(self, repo, branch):
        return next((n for n, pr in self.prs.items() if pr["state"] == "open"), None)

    def create_pr(self, repo, branch, title, body):
        number = len(self.prs) + 1
        self.prs[number] = {"state": "open", "branch": branch, "body": body}
        return number

    def edit_pr(self, repo, number, body):
        self.prs[number]["body"] = body

    def checks(self, repo, number, head):
        return self.states

    def merge(self, repo, number, head):
        clone, branch = self.folder / f"merge{number}", self.prs[number]["branch"]
        run(["git", "clone", "-q", "-c", "core.autocrlf=false", str(self.folder / "wiki.git"), str(clone)], check=True, capture_output=True)
        assert git(clone, "rev-parse", f"origin/{branch}") == head
        git(clone, "merge", "-q", "--squash", head)
        git(clone, "commit", "-q", "-m", "squash")
        git(clone, "push", "-q", "origin", "HEAD:main", f":{branch}")
        self.prs[number]["state"] = "merged"
        self.merges.append(number)
        return git(clone, "rev-parse", "HEAD")

    def issue_bodies(self, repo):
        return [body for _, body in self.issues]

    def create_issue(self, repo, title, body):
        self.issues.append((title, body))


class Job(unittest.TestCase):
    def setUp(self):
        isolate_tool(self, wiki_updates)
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        pages = {p.stem.replace("__", ":").replace("_", " "): p.read_text(encoding="utf-8")
                 for folder in (PAGES, SAVED) for p in folder.glob("*.wiki") if p.stem != "Sample_Skills"}
        for title in ("Main Page", "All Runewords", "All Druid Skills", "RWChests", "RWShields", "RWQuivers"):
            pages.setdefault(title, f"{title} text.\n")
        index = json.loads((PAGES / "index.json").read_text(encoding="utf-8"))
        for title in ("Patch Notes", "Patch:Season 14", "Patch:Season 13"):
            index[title] = {"changed": OLD, "file": "", "revision": 20,
                            "source": f"{HOST}/wiki/{title.replace(' ', '_')}"}
        files = {"index.json": "", "redirects.json": "{}\n"}
        for title, entry in index.items():
            entry["file"] = f"pages/{title.replace(':', '__').replace(' ', '_')}.wiki"
            files[entry["file"]] = pages.setdefault(title, "")
        files["index.json"] = json.dumps(index)

        body = source.sections(ELEMENTAL, 2)["Hurricane"]
        self.entry = {"page": "Elemental Skills", "section": "Hurricane", "wiki_sha": corrections.fingerprint(body),
                      "find": "lasts a while", "text": "lasts 60 seconds", "why": "The skill table says so."}
        self.settings = json.loads((ROOT / "pd2rx/wiki/updates.json").read_text(encoding="utf-8"))
        self.settings.update(enabled=True, wiki=HOST, sitemap=f"{HOST}/sitemap-index.xml", api=f"{HOST}/w/api.php",
                             baseline={"season": 14, "patch": 2, "dll_sha256": "a" * 64})

        def start(folder):
            pin = git(repository(folder, "wiki", files)[1], "rev-parse", "HEAD")
            repository(folder, "pd2rX", {
                "pd2rx/wiki/pin.txt": pin + "\n", "pd2rx/wiki/corrections/druid-elemental.json": json.dumps([self.entry]),
                "pd2rx/wiki/updates.json": json.dumps(self.settings),
                "pd2-baseline.json": json.dumps({"dlls": {"ProjectDiablo.dll": "a" * 64}})})
            return pin

        self.pin = seeded("wiki_updates", start, self.folder)
        self.wiki_bare, self.wiki = self.folder / "wiki.git", self.folder / "wiki"
        self.root_bare, self.root = self.folder / "pd2rX.git", self.folder / "pd2rX"
        self.site = FakeWiki({title: text or f"{title}.\n" for title, text in pages.items()})
        self.hub, self.waits = FakeGitHub(self.folder), []
        # The sample tables, plus the icon sheet the website reads (as in test_wiki.py).
        self.tables = self.folder / "tables"
        shutil.copytree(PAGES / "root", self.tables)
        sprite = self.tables / "files/data/hd/global/ui/spells/druid/drskillicon.sprite"
        sprite.parent.mkdir(parents=True)
        sprite.write_bytes(b"SpA1" + struct.pack("<HH8I", 31, 1, 62, 1, 0, 62, 0, 0, 248, 4) + bytes(range(248)))

    def daily(self):
        with redirect_stdout(io.StringIO()) as out:
            code = wiki_updates.update(self.root, self.wiki, self.hub, self.site, self.waits.append, self.tables)
        self.out = out.getvalue()
        return code

    def pinned(self):
        return git(self.root_bare, "show", "main:pd2rx/wiki/pin.txt").strip()

    def published(self, path, ref="main"):
        return git(self.wiki_bare, "show", f"{ref}:{path}") + "\n"

    def heads(self):
        return [git(bare, "for-each-ref", "--format=%(refname) %(objectname)")
                for bare in (self.wiki_bare, self.root_bare)]

    def assert_nothing_published(self, before):
        self.assertEqual((self.heads(), self.hub.pushes, self.hub.prs, self.hub.merges, self.pinned()),
                         (before, [], {}, [], self.pin))
        self.assertEqual(git(self.wiki, "status", "--porcelain"), "")


class Changes(Job):
    def test_a_change_elsewhere_is_merged_and_the_pin_moves(self):
        self.site.edit("Elemental Skills", ELEMENTAL + "\n== Twister ==\nNew words.\n")
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual(self.hub.merges, [1], self.out + str(self.hub.prs))
        self.assertIn("New words.", self.published("pages/Elemental_Skills.wiki"))
        self.assertEqual(self.pinned(), git(self.wiki_bare, "rev-parse", "main"))
        self.assertEqual(sorted(self.site.asked()), ["Elemental Skills", "Patch Notes", "Patch:Season 14"])
        entry = json.loads(self.published("index.json"))["Elemental Skills"]
        self.assertEqual((entry["revision"], entry["changed"]), (101, NEW))
        self.assertIn("Changelog: none", git(self.root_bare, "log", "-1", "--format=%B", "main"))

    def test_a_change_in_a_corrected_section_waits_for_a_person(self):
        self.site.edit("Elemental Skills", ELEMENTAL.replace("lasts a while", "lasts a long while"))
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual((self.hub.merges, self.pinned()), ([], self.pin), self.out)
        self.assertIn("correction flagged: Elemental Skills / Hurricane", self.hub.prs[1]["body"])
        self.assertIn("long while", self.published("pages/Elemental_Skills.wiki", wiki_updates.BRANCH))
        self.assertNotIn("long while", self.published("pages/Elemental_Skills.wiki"))

        # The next day asks for nothing again; once the correction is rewritten, the same pull request merges.
        self.site.requests.clear()
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual((self.site.asked(), self.hub.merges), ([], []))
        body = source.sections(self.site.pages["Elemental Skills"][0], 2)["Hurricane"]
        entry = {**self.entry, "wiki_sha": corrections.fingerprint(body), "find": "lasts a long while"}
        write(self.root / "pd2rx/wiki/corrections/druid-elemental.json", json.dumps([entry]))
        git(self.root, "commit", "-qam", "correction")
        git(self.root, "push", "-q", "origin", "HEAD:main")
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual(self.hub.merges, [1], self.out)
        self.assertEqual(self.pinned(), git(self.wiki_bare, "rev-parse", "main"))

    def test_a_page_that_lost_most_of_its_text_waits(self):
        self.site.edit("Elemental Skills", "== Hurricane ==\nThe storm lasts a while.\n")
        self.site.edit("Main Page", "x\n")
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual(self.hub.merges, [], self.out)
        self.assertIn("lost more than half", self.hub.prs[1]["body"])

    def test_a_failing_or_unreported_check_waits(self):
        self.site.edit("RWHelms", self.site.pages["RWHelms"][0] + "More.\n")
        self.hub.states = ["FAILURE"]
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual((self.hub.merges, self.pinned()), ([], self.pin), self.out)
        self.hub.states = ["SUCCESS"]
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual(self.hub.merges, [1], self.out)

    def test_a_main_that_moved_while_the_pull_request_waited_still_merges(self):
        self.site.edit("RWHelms", self.site.pages["RWHelms"][0] + "More.\n")
        self.hub.states = ["FAILURE"]
        self.assertEqual(self.daily(), 0, self.out)
        other = self.folder / "other"
        run(["git", "clone", "-q", "-c", "core.autocrlf=false", str(self.wiki_bare), str(other)], check=True,
            capture_output=True)
        write(other / "README.md", "A person's note.\n")
        git(other, "add", "README.md")
        git(other, "commit", "-q", "-m", "note")
        git(other, "push", "-q", "origin", "HEAD:main")
        self.hub.states = ["SUCCESS"]
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual(self.hub.merges, [1], self.out)
        self.assertEqual(self.pinned(), git(self.wiki_bare, "rev-parse", "main"))

    def test_a_correction_that_reaches_main_during_the_run_keeps_the_pin(self):
        other = self.folder / "other"
        run(["git", "clone", "-q", "-c", "core.autocrlf=false", str(self.root_bare), str(other)], check=True,
            capture_output=True)

        def correct(entries):
            write(other / "pd2rx/wiki/corrections/druid-elemental.json", json.dumps(entries))
            git(other, "commit", "-qam", "corrections")
            git(other, "push", "-q", "origin", "HEAD:main")

        correct([])
        git(self.root, "pull", "-q")
        self.site.edit("Elemental Skills", ELEMENTAL.replace("lasts a while", "lasts a long while"))
        merge = self.hub.merge

        def merge_while_a_person_corrects_the_old_text(*args):
            correct([self.entry])
            return merge(*args)

        self.hub.merge = merge_while_a_person_corrects_the_old_text
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual((self.hub.merges, self.pinned()), ([1], self.pin), self.out)
        self.assertIn("correction flagged: Elemental Skills / Hurricane", self.out)
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual(self.pinned(), self.pin, self.out)

    def test_text_that_does_not_build_waits(self):
        self.site.edit("MediaWiki:Sidebar", "no menu at all\n* Skills\n** Mercenary Skills|x\n", listed="Main Page")
        with unittest.mock.patch.object(wiki_updates.site, "write", side_effect=KeyError("Skills")):
            self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual(self.hub.merges, [], self.out)
        self.assertIn("does not build", self.hub.prs[1]["body"])
        self.assertIn("MediaWiki:Sidebar", self.site.asked())

    def test_a_touched_page_is_recorded_and_not_asked_for_again(self):
        self.site.times["RWHelms"] = NEW
        self.site.pages["RWHelms"] = (self.site.pages["RWHelms"][0], 6)
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual(json.loads(self.published("sitemap.json")), {"RWHelms": NEW})
        self.site.requests.clear()
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual(self.site.asked(), [], self.out)

    def test_new_pages_are_imported_unless_the_first_import_left_their_kind_out(self):
        for title in ("New Page", "User:Someone", "Guide:Build", "Guilds", "Maps/de"):
            self.site.edit(title, "Some new text.\n")
        self.site.edit("Old Name", "#REDIRECT [[RWHelms#Lore]]\n")
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual(sorted(self.site.asked()), ["New Page", "Old Name", "Patch Notes", "Patch:Season 14"])
        self.assertEqual(json.loads(self.published("index.json"))["New Page"],
                         {"changed": NEW, "file": "pages/New_Page.wiki", "revision": 101,
                          "source": f"{HOST}/wiki/New_Page"})
        self.assertEqual(json.loads(self.published("redirects.json")), {"Old Name": "RWHelms#Lore"})

    def test_the_pin_follows_a_pull_request_a_person_merged(self):
        write(self.wiki / "README.md", "by hand\n")
        git(self.wiki, "add", "-A")
        git(self.wiki, "commit", "-qm", "by hand")
        git(self.wiki, "push", "-q", "origin", "HEAD:main")
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual(self.pinned(), git(self.wiki_bare, "rev-parse", "main"), self.out)


class Held(Job):
    def test_patch_notes_past_the_baseline_stop_updates_and_one_issue_says_so(self):
        season = self.site.pages["Patch:Season 14"][0] + "==Season 14 Patch #3==\n* Newer.\n"
        self.site.edit("Patch:Season 14", season, listed="Patch Notes")
        self.site.edit("Elemental Skills", ELEMENTAL + "Newer.\n")
        before = self.heads()
        for _ in range(2):
            self.assertEqual(self.daily(), 0, self.out)
        self.assert_nothing_published(before)
        self.assertEqual(len(self.hub.issues), 1, self.out)
        self.assertIn("Season 14 patch 3", self.hub.issues[0][1])
        self.assertEqual(set(self.site.asked()), {"Patch Notes", "Patch:Season 14"})

    def test_a_new_season_is_past_the_baseline(self):
        self.site.edit("Patch:Season 15", "= Season 15 =\n")
        self.site.edit("Patch Notes", "{{:Patch:Season_15}}\n" + self.site.pages["Patch Notes"][0])
        before = self.heads()
        self.assertEqual(self.daily(), 0, self.out)
        self.assert_nothing_published(before)
        self.assertIn("Season 15 patch 0", self.hub.issues[0][1])

    def test_a_moved_baseline_holds_until_its_patch_is_recorded(self):
        write(self.root / "pd2-baseline.json", json.dumps({"dlls": {"ProjectDiablo.dll": "b" * 64}}))
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual((self.site.requests, len(self.hub.issues)), ([], 1), self.out)

    def test_a_patch_heading_that_cannot_be_read_changes_nothing(self):
        season = self.site.pages["Patch:Season 14"][0] + "==Season 14 Hotfix==\n"
        self.site.edit("Patch:Season 14", season, listed="Patch Notes")
        before = self.heads()
        self.assertEqual(self.daily(), 1, self.out)
        self.assert_nothing_published(before)


class Failures(Job):
    def fails(self, matches, answer):
        self.site.edit("Elemental Skills", ELEMENTAL + "Newer.\n")
        self.site.broken = (matches, answer)
        before = self.heads()
        self.assertEqual(self.daily(), 1, self.out)
        self.assert_nothing_published(before)

    def test_a_failed_page_download_changes_nothing(self):
        self.fails(lambda url: "Elemental" in url, (500, b""))

    def test_a_dropped_connection_changes_nothing(self):
        self.fails(lambda url: "Elemental" in url, wiki_updates.DownloadError("reset"))

    def test_a_cut_answer_changes_nothing(self):
        self.fails(lambda url: "Elemental" in url, (200, b'{"query": {"pages": ['))

    def test_an_api_error_changes_nothing(self):
        self.fails(lambda url: "api.php" in url, (200, b'{"error": {"code": "maxlag"}}'))

    def test_a_cut_sitemap_changes_nothing(self):
        self.fails(lambda url: url.endswith(".gz"), (200, gzip.compress(b"<urlset>")[:12]))

    def test_an_unreachable_robots_file_stops_before_any_other_request(self):
        self.fails(lambda url: url.endswith("robots.txt"), (503, b""))
        self.assertEqual(len(self.site.requests), 1)


class Manners(Job):
    def test_robots_rules_are_followed(self):
        self.site.robots = "User-agent: *\nDisallow: /w/\n"
        self.site.edit("Elemental Skills", ELEMENTAL + "Newer.\n")
        before = self.heads()
        self.assertEqual(self.daily(), 1, self.out)
        self.assert_nothing_published(before)
        self.assertIn("robots.txt does not allow", self.out)
        self.assertNotIn("api.php", " ".join(self.site.requests))

    def test_requests_are_spaced_by_the_crawl_delay(self):
        self.site.edit("Elemental Skills", ELEMENTAL + "Newer.\n")
        self.assertEqual(self.daily(), 0, self.out)
        self.assertEqual(self.waits, [7.0] * (len(self.site.requests) - 1))

    def test_the_longest_robots_rule_of_our_group_wins(self):
        robots = wiki_updates.Robots("User-agent: other\nDisallow: /\n\nUser-agent: *\nDisallow: /w/\n"
                                     "Allow: /w/api.php\nDisallow: /*?action=\nDisallow: /a$\n", "wiki-update-bot/1.0")
        for path, allowed in (("/w/api.php?titles=x", True), ("/w/index.php", False), ("/x?action=raw", False),
                              ("/a", False), ("/ab", True), ("/wiki/Maps", True)):
            with self.subTest(path):
                self.assertEqual(robots.allows(HOST + path), allowed)

    def test_the_client_name_is_generic_and_redirects_are_not_followed(self):
        seen = []

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):
                seen.append(self.headers["User-Agent"])
                self.send_response(302)
                self.send_header("Location", "/elsewhere")
                self.end_headers()

            def log_message(self, *args):
                pass

        server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        committed = json.loads((ROOT / "pd2rx/wiki/updates.json").read_text(encoding="utf-8"))
        status, _ = wiki_updates.fetch(f"http://127.0.0.1:{server.server_port}/", committed["user_agent"])
        self.assertEqual((status, seen), (302, ["wiki-update-bot/1.0"]))


class Switch(Job):
    def test_the_committed_switch_is_off(self):
        committed = json.loads((ROOT / "pd2rx/wiki/updates.json").read_text(encoding="utf-8"))
        self.assertIs(committed["enabled"], False)
        with redirect_stdout(io.StringIO()) as out:
            wiki_updates.main(["switch"])
        self.assertEqual(out.getvalue(), "on=false\n")

    def test_off_means_no_request_and_no_call(self):
        def forbidden(*args, **kwargs):
            raise AssertionError(f"called while off: {args}")

        for value in (False, "true", None):
            write(self.root / "pd2rx/wiki/updates.json", json.dumps({**self.settings, "enabled": value}))
            with unittest.mock.patch.object(wiki_updates, "git", forbidden), \
                    unittest.mock.patch.object(wiki_updates, "fetch", forbidden), \
                    unittest.mock.patch.object(wiki_updates, "GitHub", return_value=self.hub), \
                    redirect_stdout(io.StringIO()):
                self.assertEqual(wiki_updates.main(["run", "--root", str(self.root), "--wiki", str(self.wiki)]), 0)
                self.assertEqual(wiki_updates.update(self.root, self.wiki, self.hub, forbidden), 0)
        self.assertEqual((self.hub.pushes, self.hub.prs, self.hub.issues), ([], {}, []))

    def test_the_workflow_skips_everything_after_the_switch_when_off(self):
        text = (ROOT / ".github/workflows/wiki-updates.yml").read_text(encoding="utf-8")
        before, after = text.split("      - name: Switch\n")
        self.assertNotIn("secrets.", before.split("    steps:\n")[1])
        self.assertIn("schedule:", before)
        self.assertIn("workflow_dispatch:", before)
        steps = [step for step in after.split("\n      - ")[1:]]
        self.assertEqual(len(steps), 4)
        for step in steps:
            self.assertIn("if: steps.switch.outputs.on == 'true'", step)

    @unittest.skipUnless(shutil.which("powershell"), "needs Windows PowerShell, the workflow's shell")
    def test_the_switch_output_is_written_as_utf8(self):
        text = (ROOT / ".github/workflows/wiki-updates.yml").read_text(encoding="utf-8")
        [line] = [row.strip() for row in text.splitlines() if "$env:GITHUB_OUTPUT" in row]
        with tempfile.TemporaryDirectory() as folder:
            output = Path(folder) / "output"
            output.touch()  # the runner makes the file before the step
            run(["powershell", "-NoProfile", "-Command", f"$state = 'on=true'; {line}"], check=True, cwd=folder,
                capture_output=True, env={**os.environ, "GITHUB_OUTPUT": str(output)})
            self.assertEqual(output.read_bytes().removeprefix(codecs.BOM_UTF8).splitlines(), [b"on=true"])


class Calls(unittest.TestCase):
    def test_the_merge_is_tied_to_the_checked_head(self):
        hub, calls = wiki_updates.GitHub(), []
        hub.gh = lambda *args: calls.append(args) or '{"mergeCommit": {"oid": "abc"}}'
        self.assertEqual(hub.merge("owner/wiki", 3, "def"), "abc")
        self.assertEqual(calls[0], ("pr", "merge", "3", "--repo", "owner/wiki", "--squash", "--delete-branch",
                                    "--match-head-commit", "def"))

    def test_checks_of_an_older_head_do_not_count(self):
        hub, calls = wiki_updates.GitHub(), []
        rollup = {"headRefOid": "old", "statusCheckRollup": [{"conclusion": "SUCCESS"}]}
        hub.gh = lambda *args: calls.append(args) or json.dumps(rollup)
        self.assertEqual(hub.checks("owner/wiki", 3, "new"), ["PENDING"])
        self.assertEqual(hub.checks("owner/wiki", 3, "old"), ["SUCCESS"])
        self.assertEqual(calls[0][-1], "headRefOid,statusCheckRollup")


if __name__ == "__main__":
    unittest.main()
