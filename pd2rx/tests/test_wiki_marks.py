"""The "explanation being checked" marks of a PD2R sync and their ticket (BRODIABLO/Diablo#2069), offline."""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import item_database as db  # noqa: E402
import upstream_sync  # noqa: E402
from wiki import content, marks, site, snapshot  # noqa: E402
from wiki.game import font, pages  # noqa: E402
from wiki.topics import druid_elemental as skill_rows, runewords  # noqa: E402

CHILD_READS = ("pd2rx/tools/",)  # Git also reads the commits of SYNC, which never change (pd2rx/tools/proofs.py)
SYNC = "a3651e94b6b5520b5d9e891b4fb23c4aa68af1c9"  # merged PD2R 5641c016: changed skills.txt, added two runewords
NEW = {("RWChests", "Authority"), ("RWWeapons", "Void")}
# the sync changed these skills' synergy numbers; Penetrate is the unchanged control
CHANGED = {("Test Skills", name) for name in ("Summon Goatman", "Summon Tainted", "Valkyrie")}
# it also reworded the charge refill line these runewords print (BRODIABLO/Diablo#2192)
CHANGED |= {("RWChests", "Stone"), ("RWChests", "Enigma"), ("RWWeapons", "Oath")}
SKILLS = sorted([name for page, name in CHANGED if page == "Test Skills"] + ["Penetrate"])


def test_topic(context):
    """A topic only this test has, over skills no page covers yet, built with the skill pages' own row functions."""
    gen = context.gen
    descs = {r["skilldesc"]: r for r in gen.tables.table("skilldesc") if r["skilldesc"]}
    rows = {gen.skills[r["*Id"]][0]: r for r in gen.tables.table("skills") if r["*Id"]}
    entries = []
    for name in SKILLS:
        row, desc = rows[name], descs[rows[name]["skilldesc"]]
        entries.append({
            "name": name, "skill_id": int(row["*Id"]), "icon_frame": 0, "source": "pd2rx",
            "description": skill_rows.described(gen.tr(desc["str long"], "")),
            "required_level": db.number(row["reqlevel"]), "corrections": [],
            "rows": [{"label": k, "values": v, "source": "pd2rx"}
                     for k, v in skill_rows.level_rows(name, row).items()],
            "synergies": skill_rows.synergies(context, row, desc)})
    return {"id": "test-skills", "title": "Test - Skills", "kind": "skills",
            "icons": {"sprite": skill_rows.ICONS, "frames": 62},
            "pages": [{"id": "Test Skills", "title": "Test Skills", "label": "Test Skills", "entries": entries}]}


def corrections():
    return content.load_corrections(ROOT / "pd2rx/wiki/corrections")


def pairs(found):
    return {(m["page"], m["section"]) for m in found}


class Replay(unittest.TestCase):
    """The tables before and after a real sync, with a topic over skills whose numbers it changed."""

    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        topic = mock.patch.object(content, "TOPICS", (runewords, SimpleNamespace(build=test_topic)))
        topic.start()
        cls.addClassCleanup(topic.stop)
        cls.before = snapshot.unpack(ROOT, f"{SYNC}^1", Path(temp.name) / "before")
        cls.after = snapshot.unpack(ROOT, SYNC, Path(temp.name) / "after")
        cls.entries = corrections()
        cls.found = marks.update([], marks.due(cls.before, cls.after, cls.entries, cls.entries), cls.entries, "5641c016")

    def test_changed_and_new_sections_are_marked(self):
        self.assertEqual(pairs(self.found), NEW | CHANGED)

    def test_both_wikis_show_the_mark_under_each_marked_section(self):
        built, _ = self.built(self.found, self.entries)
        in_game, website = set(), set()
        for page in pages.pages(built, font.load(ROOT)):
            names = {e["name"] for t in built["topics"] for p in t["pages"] if p["id"] == page.target
                     for e in p["entries"]}
            name = None
            for node in page.column.children:
                text = node["fields"].get("text")
                name = text if text in names else name
                if text == marks.LABEL:
                    in_game.add((page.target, name))
        for topic in built["topics"]:
            for found in topic["pages"]:
                html = site.Page(found["id"], [])
                site.entries(html, site.renderer_of(topic["kind"]), found, {})
                website |= {(found["id"], entry["name"]) for entry in found["entries"]
                            if entry.get("checking") and marks.LABEL in "".join(html.parts)}
                self.assertEqual("".join(html.parts).count(marks.LABEL),
                                 sum(bool(e.get("checking")) for e in found["entries"]))
        self.assertEqual(in_game, NEW | CHANGED)
        self.assertEqual(website, NEW | CHANGED)

    def test_the_one_ticket_lists_every_section_the_replay_marked(self):
        [call] = ticket_calls(self.found, [])
        body = call[call.index("--body") + 1]
        for page, section in NEW | CHANGED:
            self.assertIn(f"{page} / {section}", body)

    def built(self, found, entries):
        path = self.after / marks.FILE
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(marks.dump(found), encoding="utf-8")
        built = content.build(self.after, entries)[0]
        return built, {(page["id"], e["name"]) for t in built["topics"] for page in t["pages"]
                       for e in page["entries"] if e.get("checking")}

    def test_the_content_file_carries_the_mark_until_the_text_is_edited_or_confirmed(self):
        _, shown = self.built(self.found, self.entries)
        self.assertEqual(shown, pairs(self.found))
        edited = self.entries + [{"page": page, "section": section, "text": "Reread.", "why": "test"}
                                 for page, section in CHANGED]
        self.assertEqual(self.built(self.found, edited)[1], NEW)
        confirmed = [m for m in self.found if m["section"] != "Void"]
        self.assertEqual(self.built(confirmed, self.entries)[1], pairs(confirmed))

    def test_a_section_edited_in_the_same_merge_gets_no_mark(self):
        edited = self.entries + [{"page": "RWWeapons", "section": "Void", "text": "Written with the sync.", "why": "test"}]
        found = marks.due(self.before, self.after, self.entries, edited)
        self.assertNotIn(("RWWeapons", "Void"), pairs(found))
        self.assertIn(("RWChests", "Authority"), pairs(found))

    def test_a_later_sync_keeps_open_marks_and_drops_edited_and_gone_ones(self):
        stale = {"page": "RWChests", "section": "Authority", "text": "0" * 16, "upstream": "old"}
        gone = {"page": "RWChests", "section": "Gone", "text": marks.written([], "RWChests", "Gone"), "upstream": "old"}
        open_mark = next(m for m in self.found if m["section"] == "Void")
        kept = marks.update([stale, gone, open_mark], [], self.entries, "new", sections={("RWWeapons", "Void")})
        self.assertEqual(kept, [open_mark])

    def test_the_file_holds_one_mark_per_line(self):
        text = marks.dump(self.found)
        self.assertEqual(json.loads(text), self.found)
        self.assertEqual(len(text.splitlines()), len(self.found) + 2)
        self.assertEqual(marks.dump([]), "[]\n")


class Website(unittest.TestCase):
    def test_the_mark_stands_under_the_entry_heading(self):
        page = site.Page("T", [])

        class Renderer:
            HEADING = 2

            @staticmethod
            def order(found):
                return found

            @staticmethod
            def render(page, entry, picture):
                page.heading(2, entry["name"], entry=True)
                page.add("<p>body</p>")

        site.entries(page, Renderer, {"entries": [{"name": "A", "checking": True}, {"name": "B"}]}, {})
        self.assertEqual("".join(page.parts).count(marks.LABEL), 1)
        self.assertIn(marks.LABEL, page.parts[1])


class Sync(unittest.TestCase):
    """The sync itself with git and gh faked: only what it does with the marker's answer."""

    def sync(self, marker_code):
        calls = []
        patch = mock.patch.object

        def fake(*args, check=True, **kwargs):
            calls.append(args)
            code = int(args[:2] == ("git", "merge-base"))  # main does not hold the commit yet
            if any(str(a).endswith("mark_wiki.py") for a in args):
                code = marker_code
            out = {("git", "rev-parse"): "5641c016" * 5, ("gh", "pr"): "https://example.org/pull/1"}.get(args[:2], "")
            return subprocess.CompletedProcess(args, code, out, "wiki: a page is over 1000 widgets" if code else "")

        with tempfile.TemporaryDirectory() as folder:
            register = Path(folder, "customizations.toml")
            register.write_bytes(b'upstream = "a"\n')
            with patch(upstream_sync, "run", fake), patch(upstream_sync, "REGISTER", register), \
                 patch(upstream_sync, "gh_json", return_value=[]), patch(upstream_sync, "ticket_filter_updates"), \
                 patch(upstream_sync, "name_counts", return_value={}), \
                 patch(upstream_sync, "release_contract_leaks", return_value=[]):
                self.assertEqual(upstream_sync.sync("o/r"), 0)
        [create] = [c for c in calls if c[:3] == ("gh", "pr", "create")]
        return calls, create[create.index("--label") + 1], create[create.index("--body") + 1]

    def test_a_clean_sync_commits_its_marks_and_still_merges_on_green(self):
        calls, labels, _ = self.sync(0)
        self.assertIn(("git", "add", marks.FILE), calls)
        self.assertIn("merge-on-green", labels)

    def test_a_wiki_that_does_not_build_holds_the_sync_for_a_person(self):
        calls, labels, body = self.sync(1)
        self.assertNotIn(("git", "add", marks.FILE), calls)
        self.assertNotIn("merge-on-green", labels)
        self.assertIn("over 1000 widgets", body)

    def test_a_ticket_that_cannot_be_written_does_not_stop_the_sync(self):
        with mock.patch.object(upstream_sync, "ticket_marks", side_effect=SystemExit("gh failed")), \
             mock.patch.object(upstream_sync, "sync", return_value=0) as merged, \
             mock.patch.dict("os.environ", {"REPO": "o/r"}):
            self.assertEqual(upstream_sync.main(), 1)  # the run is red, the merge happened
        merged.assert_called_once_with("o/r")


def ticket_calls(found, issues):
    """The `gh issue` calls of the sync's ticket step, with gh faked: nothing is posted."""
    calls = []

    def fake(*args, **kwargs):
        calls.append(args)
        return subprocess.CompletedProcess(args, 0, "", "")

    with mock.patch.object(upstream_sync, "open_marks", return_value=found), \
         mock.patch.object(upstream_sync, "gh_json", return_value=issues), \
         mock.patch.object(upstream_sync, "run", fake):
        upstream_sync.ticket_marks("o/r")
    return [c for c in calls if c[:2] == ("gh", "issue")]


class Ticket(unittest.TestCase):
    """The sync's ticket step with a fake gh: nothing is posted."""

    FOUND = [{"page": "RWWeapons", "section": "Void", "text": "x", "upstream": "5641c016"},
             {"page": "Elemental Skills", "section": "Hurricane", "text": "y", "upstream": "5641c016"}]

    def body(self, call):
        return call[call.index("--body") + 1]

    def test_one_ticket_lists_every_marked_section(self):
        [call] = ticket_calls(self.FOUND, [])
        self.assertEqual(call[2], "create")
        self.assertIn("RWWeapons / Void", self.body(call))
        self.assertIn("Elemental Skills / Hurricane", self.body(call))

    def test_the_open_ticket_is_updated_and_left_alone_when_nothing_changed(self):
        [first] = ticket_calls(self.FOUND, [])
        issue = {"number": 7, "title": upstream_sync.MARKS_TITLE, "body": "older"}
        [call] = ticket_calls(self.FOUND, [issue])
        self.assertEqual(call[2:4], ("edit", "7"))
        self.assertEqual(ticket_calls(self.FOUND, [dict(issue, body=self.body(first) + "\r\n")]), [])

    def test_the_ticket_closes_when_no_mark_is_left(self):
        issue = {"number": 7, "title": upstream_sync.MARKS_TITLE, "body": "older"}
        [call] = ticket_calls([], [issue])
        self.assertEqual(call[2:4], ("close", "7"))
        self.assertEqual(ticket_calls([], []), [])


if __name__ == "__main__":
    unittest.main()
