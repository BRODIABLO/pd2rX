"""The "explanation being checked" marks of a PD2R sync and their ticket (BRODIABLO/Diablo#2069), offline."""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import upstream_sync  # noqa: E402
from wiki import content, marks, site, snapshot  # noqa: E402

SYNC = "a3651e94b6b5520b5d9e891b4fb23c4aa68af1c9"  # merged PD2R 5641c016: changed skills.txt, added two runewords
NEW = {("RWChests", "Authority"), ("RWWeapons", "Void")}


def corrections():
    return content.load_corrections(ROOT / "pd2rx/wiki/corrections")


def pairs(found):
    return {(m["page"], m["section"]) for m in found}


class Replay(unittest.TestCase):
    """The tables before and after a real sync, plus one Druid number, since no past sync changed a covered one."""

    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.before = snapshot.unpack(ROOT, f"{SYNC}^1", Path(temp.name) / "before")
        cls.after = snapshot.unpack(ROOT, SYNC, Path(temp.name) / "after")
        table = cls.after / "files/data/global/excel/skills.txt"
        lines = table.read_bytes().split(b"\n")
        head = lines[0].split(b"\t")
        for i, line in enumerate(lines):
            cells = line.split(b"\t")
            if cells[0] == b"Hurricane":
                cells[head.index(b"EMin")] = b"99"
                lines[i] = b"\t".join(cells)
        table.write_bytes(b"\n".join(lines))
        cls.entries = corrections()
        cls.found = marks.update([], marks.due(cls.before, cls.after, cls.entries, cls.entries), cls.entries, "5641c016")

    def test_changed_and_new_sections_are_marked(self):
        self.assertEqual(pairs(self.found), NEW | {("Elemental Skills", "Hurricane")})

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
        edited = [dict(e, text=e["text"] + " Now 99.") if e["section"] == "Hurricane" and e.get("text") else e
                  for e in self.entries]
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


class Ticket(unittest.TestCase):
    """The sync's ticket step with a fake gh: nothing is posted."""

    def run_step(self, found, issues):
        calls = []

        def fake(*args, **kwargs):
            calls.append(args)
            return subprocess.CompletedProcess(args, 0, "", "")

        with mock.patch.object(upstream_sync, "open_marks", return_value=found), \
             mock.patch.object(upstream_sync, "gh_json", return_value=issues), \
             mock.patch.object(upstream_sync, "run", fake):
            upstream_sync.ticket_marks("o/r")
        return [c for c in calls if c[:2] == ("gh", "issue")]

    FOUND = [{"page": "RWWeapons", "section": "Void", "text": "x", "upstream": "5641c016"},
             {"page": "Elemental Skills", "section": "Hurricane", "text": "y", "upstream": "5641c016"}]

    def body(self, call):
        return call[call.index("--body") + 1]

    def test_one_ticket_lists_every_marked_section(self):
        [call] = self.run_step(self.FOUND, [])
        self.assertEqual(call[2], "create")
        self.assertIn("RWWeapons / Void", self.body(call))
        self.assertIn("Elemental Skills / Hurricane", self.body(call))

    def test_the_open_ticket_is_updated_and_left_alone_when_nothing_changed(self):
        [first] = self.run_step(self.FOUND, [])
        issue = {"number": 7, "title": upstream_sync.MARKS_TITLE, "body": "older"}
        [call] = self.run_step(self.FOUND, [issue])
        self.assertEqual(call[2:4], ("edit", "7"))
        self.assertEqual(self.run_step(self.FOUND, [dict(issue, body=self.body(first) + "\r\n")]), [])

    def test_the_ticket_closes_when_no_mark_is_left(self):
        issue = {"number": 7, "title": upstream_sync.MARKS_TITLE, "body": "older"}
        [call] = self.run_step([], [issue])
        self.assertEqual(call[2:4], ("close", "7"))
        self.assertEqual(self.run_step([], []), [])


if __name__ == "__main__":
    unittest.main()
