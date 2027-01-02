"""Tests for pd2rx/tools/check_customizations.py on a throwaway git repo. Run: python -m unittest discover pd2rx/tests"""

import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import git_fixture

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import check_customizations as cc  # noqa: E402

RUNES = "files/data/global/excel/runes.txt"
STRINGS = "files/data/local/lng/strings/item-runes.json"
ROW_ENTRY = """
[[change]]
id = "zod-level"
kind = "row"
file = "files/data/global/excel/runes.txt"
key = { Name = "r33" }
cells = { level = "50" }
"""


def table(*rows: str) -> bytes:
    return ("Name\tlevel\r\n" + "".join(f"{r}\r\n" for r in rows)).encode()


class CheckCustomizations(unittest.TestCase):
    def setUp(self):
        git_fixture.isolate_tool(self, cc)
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        home = Path(self.tmp.name)
        git_fixture.seeded("check_customizations", self.start, home)
        self.repo = home

    def start(self, folder):
        self.repo = folder
        self.git("init", "-q")
        self.git("config", "user.email", "t@t")
        self.git("config", "user.name", "t")
        self.write(RUNES, table("r01\t1", "r33\t69"))
        self.write(STRINGS, b'[{"id": 1, "Key": "r01"}]')
        self.write("companions.toml", b"a = 1\n")
        self.write("other.toml", b"b = 1\n")
        self.commit_tag("v1")

    def git(self, *args):
        git_fixture.run(["git", "-C", str(self.repo), *args], check=True, capture_output=True)

    def write(self, path, data: bytes):
        (self.repo / path).parent.mkdir(parents=True, exist_ok=True)
        (self.repo / path).write_bytes(data)

    def commit_tag(self, tag=None):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", tag or "change")
        if tag:
            self.git("tag", tag)

    def run_check(self, entries="", sync=None):
        register = self.repo / "pd2rx" / "register.toml"  # under pd2rx/, so the unregistered check ignores it
        register.parent.mkdir(exist_ok=True)
        register.write_text('upstream = "v1"\n' + entries, encoding="utf-8")
        return cc.run(self.repo, register, sync)

    def test_clean_tree_passes(self):
        self.assertEqual(self.run_check().code, 0)

    def test_customization_in_place_passes(self):
        self.write(RUNES, table("r01\t1", "r33\t50"))
        self.assertEqual(self.run_check(ROW_ENTRY).code, 0)

    def test_lost_customization_fails(self):
        report = self.run_check(ROW_ENTRY)  # tree still has PD2R's 69
        self.assertEqual(report.code, 1)
        self.assertIn("register says '50'", report.fails[0])

    def test_missing_row_fails(self):
        self.write(RUNES, table("r01\t1", "r01\t1"))
        self.assertIn("0 rows match", self.run_check(ROW_ENTRY).fails[0])

    def test_added_numbered_row_fails(self):
        self.write(RUNES, table("r01\t1", "r33\t69", "r99\t1"))
        self.assertIn("pin new rows in identities.toml", self.run_check().fails[0])

    def test_added_string_id_fails(self):
        self.write(STRINGS, b'[{"id": 1, "Key": "r01"}, {"id": 90000, "Key": "new"}]')
        self.assertIn("90000", self.run_check().fails[0])

    def test_upstream_touched_row_needs_review(self):
        self.write(RUNES, table("r01\t1", "r33\t70"))  # PD2R v2 changes the Zod row
        self.commit_tag("v2")
        self.write(RUNES, table("r01\t1", "r33\t50"))  # pd2rX's change re-applied after the merge
        report = self.run_check(ROW_ENTRY, sync="v2")
        self.assertEqual(report.code, 2)
        self.assertIn("PD2R changed", report.needs[0])

    def test_upstream_untouched_row_passes_sync(self):
        self.write(RUNES, table("r01\t2", "r33\t69"))  # PD2R v2 changes another row only
        self.commit_tag("v2")
        self.write(RUNES, table("r01\t2", "r33\t50"))
        self.assertEqual(self.run_check(ROW_ENTRY, sync="v2").code, 0)

    def test_file_entry(self):
        self.write("mod.json", b'{"name": "pd2rX"}')
        entry = '[[change]]\nid = "m"\nkind = "file"\nfile = "mod.json"\ncontains = [\'"name": "pd2rX"\']\n'
        self.assertEqual(self.run_check(entry).code, 0)
        self.write("mod.json", b'{"name": "PD2Resurrected"}')
        self.assertEqual(self.run_check(entry).code, 1)

    def test_file_entry_excludes(self):
        self.write("release.toml", b'folder = "pd2rX"\npaths = ["pd2rX.mpq/a/"]\n')
        entry = '[[change]]\nid = "r"\nkind = "file"\nfile = "release.toml"\nexcludes = ["PD2Resurrected"]\n'
        self.assertEqual(self.run_check(entry).code, 0)
        self.write("release.toml", b'folder = "pd2rX"\npaths = ["pd2rX.mpq/a/", "PD2Resurrected.mpq/b/"]\n')
        report = self.run_check(entry)
        self.assertEqual(report.code, 1)
        self.assertIn("PD2Resurrected", report.fails[0])

    # --- unregistered changes (BRODIABLO/Diablo#847)

    def test_unregistered_row_fails_naming_the_row(self):
        self.write(RUNES, table("r01\t1", "r33\t50"))
        report = self.run_check()
        self.assertEqual(report.code, 1)
        self.assertIn(f"{RUNES} line 3 (Name='r33')", report.fails[0])
        self.assertIn("pd2rx/README.md", report.fails[0])

    def test_committed_unregistered_row_fails(self):
        self.write(RUNES, table("r01\t1", "r33\t50"))
        self.commit_tag()
        self.assertIn("Name='r33'", self.run_check().fails[0])

    def test_row_change_outside_cells_fails(self):
        self.write("files/data/global/excel/misc.txt", b"Name\tlevel\tcost\r\nhp1\t1\t10\r\n")
        self.commit_tag("v1b")
        self.git("tag", "-f", "v1")
        self.write("files/data/global/excel/misc.txt", b"Name\tlevel\tcost\r\nhp1\t5\t20\r\n")
        entry = ('[[change]]\nid = "hp"\nkind = "row"\nfile = "files/data/global/excel/misc.txt"\n'
                 'key = { Name = "hp1" }\ncells = { level = "5" }\n')
        report = self.run_check(entry)
        self.assertEqual(report.code, 1)
        self.assertIn("['cost']", report.fails[0])

    def test_file_entry_does_not_cover_a_table(self):
        self.write(RUNES, table("r01\t1", "r33\t50"))
        entry = f'[[change]]\nid = "t"\nkind = "file"\nfile = "{RUNES}"\n'
        self.assertIn("no kind = \"row\" entry", self.run_check(entry).fails[0])

    def test_custom_plugin_table_needs_a_file_entry(self):
        # a custom table of a plugin (excel/d2rloader/<plugin>/) is pd2rX's own file, not a PD2R table (Diablo#859)
        path = "files/data/global/excel/d2rloader/core-ui/skillpoints.txt"
        self.write(path, b"SkillPointsPerCtrlClick\r\n5\r\n")
        self.assertIn('no kind = "file" entry', self.run_check().fails[0])
        entry = f'[[change]]\nid = "sp"\nkind = "file"\nfile = "{path}"\ncontains = ["SkillPointsPerCtrlClick"]\n'
        self.assertEqual(self.run_check(entry).code, 0)

    def test_unregistered_string_fails(self):
        self.write(STRINGS, b'[{"id": 1, "Key": "r01", "enUS": "El"}]')
        report = self.run_check()
        self.assertEqual(report.code, 1)
        self.assertIn(f"{STRINGS} string id 1 ('r01')", report.fails[0])

    def test_registered_string_passes(self):
        self.write(STRINGS, b'[{"id": 1, "Key": "r01", "enUS": "El"}]')
        entry = f'[[change]]\nid = "s"\nkind = "string"\nfile = "{STRINGS}"\nkey = {{ id = 1 }}\ncells = {{ enUS = "El" }}\n'
        self.assertEqual(self.run_check(entry).code, 0)
        self.write(STRINGS, b'[{"id": 1, "Key": "r01", "enUS": "Eld"}]')
        self.assertIn("register says 'El'", self.run_check(entry).fails[0])

    def test_unregistered_file_fails(self):
        self.write("mod.json", b'{"name": "pd2rX"}')
        report = self.run_check()
        self.assertEqual(report.code, 1)
        self.assertIn("mod.json: added with no kind = \"file\" entry", report.fails[0])

    def test_deleted_file_fails(self):
        (self.repo / STRINGS).unlink()
        self.assertTrue(any("deleted" in f for f in self.run_check().fails))

    def entry_deleting(self, path):
        return f'[[change]]\nid = "d"\nkind = "file"\nfile = "{path}"\ndeleted = true\n'

    def test_registered_deletion_passes(self):
        (self.repo / "companions.toml").unlink()
        self.assertEqual(self.run_check(self.entry_deleting("companions.toml")).code, 0)

    def test_registered_deletion_covers_only_its_file(self):
        (self.repo / "companions.toml").unlink()
        (self.repo / "other.toml").unlink()
        report = self.run_check(self.entry_deleting("companions.toml"))
        self.assertEqual(report.code, 1)
        self.assertTrue(any("other.toml" in f and "deleted" in f for f in report.fails))

    def test_deletion_entry_for_a_present_file_fails(self):
        report = self.run_check(self.entry_deleting("companions.toml"))
        self.assertEqual(report.code, 1)
        self.assertIn("pd2rX deletes it", report.fails[0])

    def test_deletion_entry_must_be_a_file_entry(self):
        (self.repo / "companions.toml").unlink()
        entry = '[[change]]\nid = "d"\nkind = "row"\nfile = "companions.toml"\nkey = {}\ncells = {}\ndeleted = true\n'
        self.assertEqual(self.run_check(entry).code, 1)

    def test_added_row_in_unnumbered_table_does_not_shift_others(self):
        tc = "files/data/global/excel/treasureclassex.txt"
        self.write(tc, b"Treasure Class\tNoDrop\tProb1\r\ntc1\t10\t1\r\ntc2\t10\t1\r\n")
        self.commit_tag("v1b")
        self.git("tag", "-f", "v1")
        self.write(tc, b"Treasure Class\tNoDrop\tProb1\r\ntc1\t5\t1\r\ntc3\t\t2\r\ntc2\t10\t1\r\n")
        entries = (f'[[change]]\nid = "a"\nkind = "row"\nfile = "{tc}"\nkey = {{ "Treasure Class" = "tc1" }}\n'
                   'cells = { NoDrop = "5" }\n'
                   f'[[change]]\nid = "b"\nkind = "row"\nfile = "{tc}"\nkey = {{ "Treasure Class" = "tc3" }}\n'
                   'cells = { Prob1 = "2" }\n')
        self.assertEqual(self.run_check(entries).fails, [])
        report = self.run_check(entries.split("[[change]]\nid = \"b\"")[0])
        self.assertEqual(len(report.fails), 1)
        self.assertIn("line 3 (Treasure Class='tc3'): added with no kind = \"row\" entry", report.fails[0])

    def test_removed_row_fails(self):
        self.write("files/data/global/excel/misc.txt", b"Name\tlevel\r\nhp1\t1\r\nhp2\t1\r\n")
        self.commit_tag("v1b")
        self.git("tag", "-f", "v1")
        self.write("files/data/global/excel/misc.txt", b"Name\tlevel\r\nhp2\t1\r\n")
        self.assertIn("row Name='hp1' removed", self.run_check().fails[0])

    def test_moved_numbered_row_fails(self):
        self.write(RUNES, table("r33\t69", "r01\t1"))  # same rows, swapped: their ids change
        report = self.run_check()
        self.assertEqual(report.code, 1)
        self.assertIn("pd2rX moves no rows in a numbered table", report.fails[0])

    def test_string_added_to_a_file_fails_even_with_a_known_id(self):
        self.write("files/data/local/lng/strings/levels.json", b"[]")
        self.commit_tag("v1b")
        self.git("tag", "-f", "v1")
        self.write("files/data/local/lng/strings/levels.json", b'[{"id": 1, "Key": "r01"}]')  # id 1 is item-runes'
        report = self.run_check()
        self.assertEqual(report.code, 1)
        self.assertIn("levels.json string id 1 ('r01'): added", report.fails[0])

    # --- a vanilla D2R strings file PD2R does not ship (pd2rx/vanilla/strings/, BRODIABLO/Diablo#839 exception)

    GEMS = "files/data/local/lng/strings/item-gems.json"
    GEMS_VANILLA = b'[{"id": 11075, "Key": "GemXp3", "enUS": "Weapons:"}]'
    GEMS_ENTRY = ('[[change]]\nid = "g"\nkind = "string"\nfile = "files/data/local/lng/strings/item-gems.json"\n'
                  'key = { id = 11075 }\ncells = { enUS = "green Weapons:" }\n')

    def test_vanilla_strings_file_with_registered_change_passes(self):
        self.write("pd2rx/vanilla/strings/item-gems.json", self.GEMS_VANILLA)
        self.write(self.GEMS, b'[{"id": 11075, "Key": "GemXp3", "enUS": "green Weapons:"}]')
        self.assertEqual(self.run_check(self.GEMS_ENTRY).fails, [])

    def test_vanilla_strings_file_unregistered_change_fails(self):
        self.write("pd2rx/vanilla/strings/item-gems.json", self.GEMS_VANILLA)
        self.write(self.GEMS, b'[{"id": 11075, "Key": "GemXp3", "enUS": "green Weapons:"}]')
        self.assertIn("changed with no kind = \"string\" entry", self.run_check().fails[0])

    def test_vanilla_strings_file_with_an_id_vanilla_lacks_fails(self):
        self.write("pd2rx/vanilla/strings/item-gems.json", self.GEMS_VANILLA)
        self.write(self.GEMS, b'[{"id": 11075, "Key": "GemXp3", "enUS": "Weapons:"}, {"id": 90000, "Key": "new"}]')
        report = self.run_check()
        self.assertTrue(any("90000" in line for line in report.fails), report.fails)

    def test_strings_file_without_vanilla_copy_still_fails(self):
        self.write(self.GEMS, self.GEMS_VANILLA)
        self.assertEqual(self.run_check().code, 1)

    def test_removed_string_fails(self):
        self.write(STRINGS, b"[]")
        self.assertIn("string id 1 removed", self.run_check().fails[0])

    def test_non_ascii_paths(self):
        accented = "caf" + chr(0xE9) + ".md"  # git quotes it unless asked not to
        self.write(f"pd2rx/{accented}", b"ours\n")
        self.assertEqual(self.run_check().code, 0)
        self.write(accented, b"new\n")
        self.assertIn(f"{accented}: added", self.run_check().fails[0])
        entry = f'[[change]]\nid = "d"\nkind = "file"\nfile = "{accented}"\ncontains = ["new"]\n'
        self.assertEqual(self.run_check(entry).code, 0)

    def test_changes_under_pd2rx_are_ignored(self):
        self.write("pd2rx/tools/new_tool.py", b"print('pd2rX')\n")
        self.commit_tag()
        self.write("pd2rx/notes.md", b"untracked\n")
        self.assertEqual(self.run_check().code, 0)

    # --- progress of a run by hand (BRODIABLO/Diablo#1349)

    def test_progress_goes_to_stderr_and_leaves_stdout_alone(self):
        self.write("mod.json", b'{"name": "pd2rX"}')
        register = self.repo / "pd2rx" / "register.toml"
        register.parent.mkdir(exist_ok=True)
        register.write_text('upstream = "v1"\n', encoding="utf-8")
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = cc.main(["--repo", str(self.repo), "--register", str(register)])
        self.assertEqual(code, 1)
        lines = out.getvalue().splitlines()
        self.assertEqual(len(lines), 1, lines)  # upstream_sync puts stdout in an issue body
        self.assertTrue(lines[0].startswith('FAIL mod.json: added with no kind = "file" entry'), lines[0])
        self.assertIn('needs a [[change]] entry', err.getvalue())  # the register rule, before the slow part
        self.assertIn("changed files 1/1", err.getvalue())

    def test_run_is_quiet_unless_asked(self):
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            self.run_check()
        self.assertEqual(err.getvalue(), "")

    def test_only_tables_and_strings_read_pd2rs_copy(self):
        for i in range(5):
            self.write(f"art/{i}.bin", b"x")
        asked = []
        real = cc.git_show
        with mock.patch.object(cc, "git_show", lambda repo, ref, path: asked.append(path) or real(repo, ref, path)):
            self.run_check()
        self.assertEqual([p for p in asked if p.startswith("art/")], [])  # one Git process each made a run take minutes

    # --- one register file per change (pd2rx/customizations/)

    def write_part(self, name, text):
        self.write(f"pd2rx/register/{name}", text.encode())

    def test_entry_in_a_part_file_is_checked(self):
        self.write(RUNES, table("r01\t1", "r33\t50"))
        self.write_part("zod.toml", ROW_ENTRY)
        self.assertEqual(self.run_check().code, 0)

    def test_lost_customization_in_a_part_file_fails(self):
        self.write_part("zod.toml", ROW_ENTRY)
        self.assertEqual(self.run_check().code, 1)

    def test_duplicate_id_across_files_fails(self):
        self.write(RUNES, table("r01\t1", "r33\t50"))
        self.write_part("zod.toml", ROW_ENTRY)
        report = self.run_check(ROW_ENTRY)
        self.assertEqual(report.code, 1)
        self.assertIn("zod-level: id used by two", report.fails[0])

    def test_upstream_in_a_part_file_fails(self):
        self.write_part("bad.toml", 'upstream = "v2"\n')
        report = self.run_check()
        self.assertIn("bad.toml: `upstream` belongs in register.toml only", report.fails[0])


class ItemStatCostPinWarnings(unittest.TestCase):
    """An itemstatcost pin needs PD2R's ItemStatCostRows constant and a descpriority below 255 (BRODIABLO/Diablo#995)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.repo = Path(self.tmp.name)
        self.manifest = cc.identities.Manifest(entries=[{"namespace": "itemstatcost", "key": "pd2rx_pin", "id": 2}])

    def tree(self, constant, priority="10"):
        for path, text in ((cc.EXCEL + "/itemstatcost.txt", f"Stat\t*ID\tdescpriority\r\na\t0\t1\r\nb\t1\t2\r\npd2rx_pin\t2\t{priority}\r\n"),
                           (cc.ENGINE_HEADER, f"inline constexpr int32_t ItemStatCostRows = {constant};\n")):
            (self.repo / path).parent.mkdir(parents=True, exist_ok=True)
            (self.repo / path).write_text(text, encoding="utf-8", newline="")

    def warnings(self):
        report = cc.Report()
        cc.check_itemstatcost_pin(self.repo, self.manifest, report)
        return report.warnings

    def test_constant_moved_with_the_pin_is_quiet(self):
        self.tree(3)
        self.assertEqual(self.warnings(), [])

    def test_pin_without_the_constant_change_warns(self):
        self.tree(2)
        self.assertIn("ItemStatCostRows is 2", self.warnings()[0])
        self.assertIn("itemstatcost-rows-constant", self.warnings()[0])

    def test_priority_at_corrupted_warns(self):
        self.tree(3, priority="255")
        self.assertIn("descpriority 255", self.warnings()[0])

    def test_no_pin_no_warning(self):
        self.tree(2)
        self.manifest = cc.identities.Manifest()
        self.assertEqual(self.warnings(), [])

    def test_warning_leaves_the_exit_code(self):
        report = cc.Report(warnings=["w"])
        self.assertEqual(report.code, 0)


if __name__ == "__main__":
    unittest.main()
