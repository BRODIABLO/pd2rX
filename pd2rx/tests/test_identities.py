"""Tests for pd2rx/tools/identities.py and its place in check_customizations.py and upstream_sync.py (BRODIABLO/Diablo#912).

The simulation tests run the fixed-start layout on pd2rX's real tables with simulated PD2R appends. Run: python -m unittest discover pd2rx/tests
"""

import json
import sys
import tempfile
import unittest
from pathlib import Path

import git_fixture

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import check_customizations as cc  # noqa: E402
import identities as ids  # noqa: E402
import upstream_sync  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
EXCEL = "files/data/global/excel"
SKILLS = f"{EXCEL}/skills.txt"
HEADER = ["skill", "*Id", "charclass"]
CUSTOM_STRINGS = ids.CUSTOM_STRINGS
STRINGS = "files/data/local/lng/strings/item-runes.json"


def rows(*names):
    return [[n, str(i), ""] for i, n in enumerate(names)]


def manifest(base=3, entries=("AmaSummon",), namespace="skills", reserve=4):
    start = base + reserve
    pinned = [{"namespace": namespace, "key": k, "id": start + i} for i, k in enumerate(entries)]
    return ids.Manifest(reserve, 60000, {namespace: base}, pinned)


def table(upstream, fillers_from, mf, custom=("AmaSummon",), namespace="skills"):
    """A pd2rX table: PD2R's rows, fillers up to the start, then the pinned rows."""
    start = mf.start(namespace)
    body = [*upstream, *(ids.filler_row(HEADER, namespace, i) for i in range(fillers_from, start))]
    body += [[k, str(start + i), "x"] for i, k in enumerate(custom)]
    return body


class TableLayout(unittest.TestCase):
    def setUp(self):
        self.mf = manifest()
        self.up = rows("A", "B", "C")
        self.ours = table(self.up, 3, self.mf)

    def check(self, up=None, ours=None, mf=None):
        return ids.check_table("skills", "skills.txt", HEADER, self.up if up is None else up,
                               self.ours if ours is None else ours, mf or self.mf)

    def test_pinned_layout_holds(self):
        self.assertEqual(self.check(), [])

    def test_upstream_append_replaces_one_filler_and_keeps_the_custom_id(self):
        up = rows("A", "B", "C", "D")
        self.assertEqual(self.check(up, table(up, 4, self.mf)), [])
        self.assertEqual(table(up, 4, self.mf)[-1][1], str(self.mf.start("skills")))

    def test_changed_prefix_is_refused(self):
        self.assertIn("prefix changed at ID 1", self.check(up=rows("A", "X", "C"))[0])

    def test_reordered_upstream_is_refused(self):
        self.assertIn("prefix changed", self.check(up=rows("B", "A", "C"))[0])

    def test_misplaced_key_is_refused(self):
        ours = self.ours[:-1] + [["Other", "7", ""]]
        self.assertIn("pinned at ID 7 but the row there is 'Other'", self.check(ours=ours)[0])

    def test_missing_key_is_refused(self):
        self.assertIn("(missing)", self.check(ours=self.ours[:-1])[0])

    def test_inexact_filler_is_refused(self):
        ours = [list(r) for r in self.ours]
        ours[4][2] = "stray"
        self.assertIn("not the exact filler", self.check(ours=ours)[0])
        ours = [list(r) for r in self.ours]
        ours[4][0] = "pd2rx_filler_9"
        self.assertIn("'pd2rx_filler_4'", self.check(ours=ours)[0])

    def test_missing_filler_is_refused(self):
        ours = self.ours[:4] + self.ours[5:]
        self.assertTrue(self.check(ours=ours))

    def test_unpinned_row_past_the_last_id_is_refused(self):
        self.assertIn("past the last pinned ID", self.check(ours=[*self.ours, ["Extra", "8", ""]])[0])

    def test_name_collision_is_refused_case_insensitively(self):
        mf = manifest(entries=("c",))
        self.assertIn("collides", "".join(self.check(ours=table(self.up, 3, mf, ("c",)), mf=mf)))

    def test_collision_with_a_filler_name_is_refused(self):
        mf = manifest(entries=("pd2rx_filler_5",))
        self.assertIn("collides", "".join(self.check(ours=table(self.up, 3, mf, ("pd2rx_filler_5",)), mf=mf)))

    def test_exhausted_reserve_is_refused(self):
        up = rows("A", "B", "C", "D", "E", "F", "G", "H")  # five appends into a four-row reserve
        self.assertIn("reserve exhausted", self.check(up, table(up[:7], 7, self.mf))[0])

    def test_full_reserve_still_holds_but_one_more_does_not(self):
        up = rows(*"ABCDEFG")
        self.assertEqual(self.check(up, table(up, 7, self.mf)), [])

    def test_ids_must_run_on_from_the_start(self):
        mf = manifest()
        mf.entries[0]["id"] += 1
        self.assertIn("contiguous run", self.check(mf=mf)[0] + "".join(self.check(mf=mf)))

    def test_expansion_separator_is_not_a_record(self):
        mf = manifest(base=2)
        up = [["A", "0", ""], ["Expansion", "", ""], ["B", "1", ""]]
        ours = [*up, *table(rows("A", "B"), 2, mf)[2:]]
        self.assertEqual(ids.check_table("skills", "t", HEADER, up, ours, mf), [])

    def test_entries_without_a_base_are_refused(self):
        mf = manifest()
        mf.base.clear()
        self.assertIn("no skills row count", self.check(mf=mf)[0])

    def test_every_numbered_table_can_pin_rows(self):
        self.assertEqual(set(cc.NUMBERED_TABLES), set(ids.ID_COLUMNS))
        for namespace in ("states", "pettype"):  # with and without an explicit ID column
            with self.subTest(namespace=namespace):
                mf = manifest(namespace=namespace)
                up = rows("A", "B", "C")
                ours = table(up, 3, mf, namespace=namespace)
                self.assertEqual(ids.check_table(namespace, "t", HEADER, up, ours, mf), [])
                with tempfile.TemporaryDirectory() as tmp:
                    path = Path(tmp) / "identities.toml"
                    path.write_text(f'[base]\n{namespace} = 3\n[[identity]]\nnamespace = "{namespace}"\nkey = "X"\nid = 19\n',
                                    encoding="utf-8")
                    self.assertEqual(ids.load(path).of(namespace)[0]["id"], 19)

    def test_pettype_filler_has_no_id_cell(self):
        self.assertEqual(ids.filler_row(["pet type", "group"], "pettype", 9), ["pd2rx_filler_9", ""])


class Regenerate(unittest.TestCase):
    def setUp(self):
        self.mf = manifest()
        self.old = ids.serialize(HEADER, rows("A", "B", "C"))
        self.mine = ids.serialize(HEADER, table(rows("A", "B", "C"), 3, self.mf))

    def regen(self, new_rows, mine=None):
        return ids.regenerate("skills", self.old, ids.serialize(HEADER, new_rows), mine or self.mine, self.mf)

    def test_append_is_absorbed_and_custom_id_is_unchanged(self):
        new = rows("A", "B", "C", "D", "E")
        got = self.regen(new)
        self.assertEqual(ids.parse_table(got)[1], table(new, 5, self.mf))
        self.assertEqual(ids.check_table("skills", "t", HEADER, new, ids.parse_table(got)[1], self.mf), [])

    def test_regeneration_is_repeatable(self):
        new = rows("A", "B", "C", "D")
        self.assertEqual(self.regen(new), self.regen(new))

    def test_our_in_place_edit_survives_and_theirs_to_other_rows_lands(self):
        mine = ids.serialize(HEADER, [["A", "0", "ours"], *table(rows("A", "B", "C"), 3, self.mf)[1:]])
        new = rows("A", "B", "C", "D")
        new[1][2] = "theirs"
        got = ids.parse_table(self.regen(new, mine))[1]
        self.assertEqual((got[0][2], got[1][2]), ("ours", "theirs"))

    def test_both_editing_one_row_is_refused(self):
        mine = ids.serialize(HEADER, [["A", "0", "ours"], *table(rows("A", "B", "C"), 3, self.mf)[1:]])
        new = rows("A", "B", "C")
        new[0][2] = "theirs"
        with self.assertRaisesRegex(ids.Refused, "both changed"):
            self.regen(new, mine)

    def test_reorder_is_refused(self):
        with self.assertRaisesRegex(ids.Refused, "row order"):
            self.regen(rows("B", "A", "C"))

    def test_collision_is_refused(self):
        with self.assertRaisesRegex(ids.Refused, "collides"):
            self.regen(rows("A", "B", "C", "AmaSummon"))

    def test_exhaustion_is_refused(self):
        with self.assertRaisesRegex(ids.Refused, "reserve exhausted"):
            self.regen(rows(*"ABCDEFGH"))

    def test_changed_columns_are_refused(self):
        with self.assertRaisesRegex(ids.Refused, "columns changed"):
            ids.regenerate("skills", self.old, ids.serialize([*HEADER, "new"], []), self.mine, self.mf)


class CustomStrings(unittest.TestCase):
    def setUp(self):
        self.mf = ids.Manifest(16, 60000, {}, [{"namespace": "strings", "key": "pd2rx_a", "id": 60000}])
        self.upstream = [{"id": 51710, "Key": "up"}]
        self.own = [{"id": 60000, "Key": "pd2rx_a", "enUS": "A"}]

    def check(self, upstream=None, own=None):
        return ids.check_strings(self.mf, self.upstream if upstream is None else upstream,
                                 self.own if own is None else own)

    def test_pinned_string_holds(self):
        self.assertEqual(self.check(), [])

    def test_id_and_key_collisions_are_refused_independently(self):
        self.assertIn("collides with a PD2R string id", self.check([{"id": 60000, "Key": "x"}])[1])
        self.assertIn("string Key", "".join(self.check([{"id": 5, "Key": "PD2RX_A"}])))

    def test_exhausted_range_is_refused(self):
        self.assertIn("reserve exhausted", self.check([{"id": 60001, "Key": "late"}])[0])

    def test_unpinned_or_mismatched_record_is_refused(self):
        self.assertIn("not pinned", self.check(own=[*self.own, {"id": 60005, "Key": "z"}])[0])
        self.assertIn("pinned 'pd2rx_a'", self.check(own=[{"id": 60000, "Key": "other"}])[0])


class StringTail(unittest.TestCase):
    """Strings pinned at the end of a named PD2R strings file (BRODIABLO/Diablo#913)."""

    def setUp(self):
        self.mf = ids.Manifest(16, 60000, {}, [
            {"namespace": "strings", "key": "pd2rx_b", "id": 60001, "file": "item-names.json"},
            {"namespace": "strings", "key": "pd2rx_a", "id": 60000, "file": "item-names.json"}])
        self.up = [{"id": 1, "Key": "r01"}, {"id": 2, "Key": "r02"}]
        self.ours = [*self.up, {"id": 60000, "Key": "pd2rx_a"}, {"id": 60001, "Key": "pd2rx_b"}]

    def check(self, up=None, ours=None, path="strings/item-names.json"):
        return ids.check_string_tail(self.mf, path, self.up if up is None else up, self.ours if ours is None else ours)

    def test_pinned_tail_holds_and_other_files_are_not_concerned(self):
        self.assertEqual(self.check(), [])
        self.assertEqual(self.check(ours=self.up, path="strings/item-runes.json"), [])

    def test_a_pinned_string_before_pd2rs_last_record_is_refused(self):
        moved = [self.up[0], self.ours[2], self.up[1], self.ours[3]]
        self.assertIn("after PD2R's last record", self.check(ours=moved)[0])

    def test_pd2r_append_goes_before_the_tail(self):
        grown = [*self.up, {"id": 3, "Key": "r03"}]
        self.assertEqual(self.check(up=grown, ours=[*grown, *self.ours[2:]]), [])
        self.assertTrue(self.check(up=grown, ours=[*self.ours, grown[2]]))  # a plain merge that appended after ours

    def test_missing_reordered_or_extra_tail_records_are_refused(self):
        self.assertIn("pins", self.check(ours=self.ours[:3])[0])
        self.assertIn("pins", self.check(ours=[*self.up, self.ours[3], self.ours[2]])[0])
        self.assertIn("pins", self.check(ours=[*self.ours, {"id": 60002, "Key": "z"}])[0])

    def test_tail_ids_and_keys_collide_with_pd2r_only(self):
        self.assertEqual(ids.check_strings(self.mf, self.up, []), [])  # the pinned records are not in the custom file
        self.assertIn("string Key", "".join(ids.check_strings(self.mf, [{"id": 7, "Key": "PD2RX_B"}], [])))
        self.assertIn("string id", "".join(ids.check_strings(self.mf, [{"id": 60001, "Key": "x"}], [])))

    def test_file_is_for_strings_and_names_a_bare_pd2r_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "identities.toml"
            for bad in ('namespace = "skills"\nkey = "A"\nid = 1\nfile = "item-names.json"',
                        'namespace = "strings"\nkey = "A"\nid = 60000\nfile = "../x.json"',
                        'namespace = "strings"\nkey = "A"\nid = 60000\nfile = "pd2rx-custom.json"'):
                path.write_text(f"[[identity]]\n{bad}\n", encoding="utf-8")
                with self.assertRaisesRegex(ids.Refused, "`file`"):
                    ids.load(path)


class CheckerAndSync(unittest.TestCase):
    """The register check on a throwaway repo with PD2R at tag v1."""

    def setUp(self):
        git_fixture.isolate_tool(self, cc)
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.mf = manifest()
        home = Path(self.tmp.name)
        git_fixture.seeded("identities", self.start, home)
        self.repo = home

    def start(self, folder):
        self.repo = folder
        for args in (("init", "-q"), ("config", "user.email", "t@t"), ("config", "user.name", "t")):
            self.git(*args)
        self.write(SKILLS, ids.serialize(HEADER, rows("A", "B", "C")))
        self.write(STRINGS, b'[{"id": 1, "Key": "r01"}]')
        self.commit("v1", tag="v1")

    def git(self, *args):
        git_fixture.run(["git", "-C", str(self.repo), *args], check=True, capture_output=True)

    def write(self, path, data):
        (self.repo / path).parent.mkdir(parents=True, exist_ok=True)
        (self.repo / path).write_bytes(data)

    def commit(self, message, tag=None):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", message)
        if tag:
            self.git("tag", tag)

    def run_check(self, pinned=True, sync=None, tail=False):
        register = self.repo / "pd2rx" / "register.toml"
        register.parent.mkdir(exist_ok=True)
        register.write_text('upstream = "v1"\n[[change]]\nid = "ama"\nkind = "row"\nfile = "%s"\n'
                            'key = { skill = "AmaSummon" }\ncells = { "*Id" = "7", charclass = "x" }\n' % SKILLS,
                            encoding="utf-8")
        manifest_file = register.with_name("identities.toml")
        manifest_file.write_text("reserve = 4\nstring_start = 60000\n[base]\nskills = 3\n"
                                 '[[identity]]\nnamespace = "skills"\nkey = "AmaSummon"\nid = 7\n'
                                 '[[identity]]\nnamespace = "strings"\nkey = "pd2rx_a"\nid = 60000\n'
                                 + (f'file = "{Path(STRINGS).name}"\n' if tail else "")
                                 if pinned else "reserve = 4\n", encoding="utf-8")
        return cc.run(self.repo, register, sync)

    def pin(self, upstream_names=("A", "B", "C"), fillers_from=3):
        self.write(SKILLS, ids.serialize(HEADER, table(rows(*upstream_names), fillers_from, self.mf)))
        self.write(CUSTOM_STRINGS, json.dumps([{"id": 60000, "Key": "pd2rx_a", "enUS": "A"}]).encode())

    def test_pinned_rows_and_strings_pass_where_unpinned_rows_fail(self):
        self.pin()
        self.assertEqual(self.run_check().fails, [])
        self.assertTrue(self.run_check(pinned=False).fails)

    def test_pd2r_append_after_a_sync_keeps_the_custom_id(self):
        self.write(SKILLS, ids.serialize(HEADER, rows("A", "B", "C", "D")))
        self.commit("v2", tag="v2")
        self.pin(("A", "B", "C", "D"), 4)
        self.assertEqual(self.run_check(sync="v2").fails, [])

    def test_stale_layout_after_an_upstream_append_fails_the_sync_check(self):
        self.write(SKILLS, ids.serialize(HEADER, rows("A", "B", "C", "D")))
        self.commit("v2", tag="v2")
        self.pin()  # still the v1 layout: a plain merge that kept the old filler where D now is
        report = self.run_check(sync="v2")
        self.assertEqual(report.code, 1)
        self.assertIn("prefix changed at ID 3", report.fails[0])

    def test_custom_string_colliding_with_a_new_pd2r_id_fails(self):
        self.write(STRINGS, b'[{"id": 1, "Key": "r01"}, {"id": 60000, "Key": "pd2r"}]')
        self.commit("v2", tag="v2")
        self.pin()
        self.assertIn("collides with a PD2R string id", "".join(self.run_check(sync="v2").fails))

    def test_renaming_a_pd2r_string_onto_a_pinned_key_fails(self):
        self.pin()
        self.write(STRINGS, b'[{"id": 1, "Key": "pd2rx_a"}]')  # upstream id 1 was "r01"
        entry = ('[[change]]\nid = "rename"\nkind = "string"\nfile = "%s"\nkey = { id = 1 }\n'
                 'cells = { Key = "pd2rx_a" }\n' % STRINGS)
        register = self.repo / "pd2rx" / "register.toml"
        self.run_check()
        register.write_text(register.read_text(encoding="utf-8") + entry, encoding="utf-8")
        report = cc.run(self.repo, register, None)
        self.assertIn("also the Key of PD2R string id 1", "".join(report.fails))

    def test_string_added_to_a_pd2r_file_still_fails(self):
        self.pin()
        self.write(STRINGS, b'[{"id": 1, "Key": "r01"}, {"id": 60000, "Key": "pd2rx_a"}]')
        self.assertTrue(self.run_check().fails)

    def pin_tail(self, pd2r=(b'{"id": 1, "Key": "r01"}',)):
        self.write(SKILLS, ids.serialize(HEADER, table(rows("A", "B", "C"), 3, self.mf)))
        self.write(STRINGS, b"[" + b", ".join([*pd2r, b'{"id": 60000, "Key": "pd2rx_a", "enUS": "A"}']) + b"]")

    def test_a_string_pinned_to_a_pd2r_file_passes_at_its_end(self):
        self.pin_tail()
        self.assertEqual(self.run_check(tail=True).fails, [])
        self.assertTrue(self.run_check().fails)  # pinned without `file`, it is an added PD2R string

    def test_a_string_pinned_to_a_pd2r_file_fails_before_pd2rs_records(self):
        self.write(SKILLS, ids.serialize(HEADER, table(rows("A", "B", "C"), 3, self.mf)))
        self.write(STRINGS, b'[{"id": 60000, "Key": "pd2rx_a"}, {"id": 1, "Key": "r01"}]')
        self.assertIn("after PD2R's last record", "".join(self.run_check(tail=True).fails))

    def test_pd2r_append_to_a_tail_file_syncs_before_the_pinned_string(self):
        self.write(STRINGS, b'[{"id": 1, "Key": "r01"}, {"id": 2, "Key": "r02"}]')
        self.commit("v2", tag="v2")
        self.pin_tail((b'{"id": 1, "Key": "r01"}', b'{"id": 2, "Key": "r02"}'))
        self.assertEqual(self.run_check(sync="v2", tail=True).fails, [])
        self.write(STRINGS, b'[{"id": 1, "Key": "r01"}, {"id": 60000, "Key": "pd2rx_a"}, {"id": 2, "Key": "r02"}]')
        self.assertTrue(self.run_check(sync="v2", tail=True).fails)

    def test_sync_resolver_refuses_files_it_does_not_pin(self):
        mf = manifest()
        self.assertIn("does not pin", upstream_sync.resolve_identity_conflicts(["files/data/global/excel/runes.txt"], "v1", "v2", mf))
        self.assertIn("does not pin", upstream_sync.resolve_identity_conflicts([], "v1", "v2", mf))


class SimulatedUpstreamGrowth(unittest.TestCase):
    """pd2rX's real tables with PD2R appending: every PD2R and custom ID keeps its place (the Beacon namespaces)."""

    NAMESPACES = {"skills": "AmaSummonProbe", "itemstatcost": "Soul_Tracker_Probe",
                  "uniqueitems": "Beacon of Hope Probe", "monstats": "amazonsoulprobe"}

    def real(self, namespace):
        header, body = ids.parse_table((REPO / EXCEL / f"{namespace}.txt").read_bytes())
        return header, body

    def pinned(self, namespace, count):
        start = count + ids.RESERVE
        return ids.Manifest(base={namespace: count}, entries=[{"namespace": namespace, "key": self.NAMESPACES[namespace],
                                                               "id": start}])

    def projected(self, namespace):
        header, body = self.real(namespace)
        mf = self.pinned(namespace, len(ids.ordinal(body)))
        custom = [self.NAMESPACES[namespace], str(mf.start(namespace))] + [""] * (len(header) - 2)
        fillers = [ids.filler_row(header, namespace, i) for i in range(len(ids.ordinal(body)), mf.start(namespace))]
        return header, body, mf, ids.serialize(header, [*body, *fillers, custom])

    def test_current_tables_accept_the_pinned_layout(self):
        for namespace in self.NAMESPACES:
            header, body, mf, ours = self.projected(namespace)
            self.assertEqual(ids.check_table(namespace, namespace, header, body, ids.parse_table(ours)[1], mf), [], namespace)

    def test_appends_up_to_the_reserve_keep_every_identity_and_the_next_one_is_refused(self):
        for namespace in self.NAMESPACES:
            header, body, mf, ours = self.projected(namespace)
            old = ids.serialize(header, body)
            before = [r[0] for r in ids.ordinal(body)]
            start = mf.start(namespace)
            for added in (1, 2, ids.RESERVE):
                grown = [*body, *([f"pd2r_{namespace}_append_{i}"] + [""] * (len(header) - 1) for i in range(added))]
                got = ids.parse_table(ids.regenerate(namespace, old, ids.serialize(header, grown), ours, mf))[1]
                keys = [r[0] for r in ids.ordinal(got)]
                self.assertEqual(keys[:len(before)], before, namespace)  # every PD2R ID is where it was
                self.assertEqual(keys[start], self.NAMESPACES[namespace])  # the custom ID did not move
                self.assertEqual(len(keys), start + 1)
                self.assertEqual(ids.check_table(namespace, namespace, header, grown, got, mf), [])
            grown = [*body, *([f"pd2r_{namespace}_append_{i}"] + [""] * (len(header) - 1) for i in range(ids.RESERVE + 1))]
            with self.assertRaisesRegex(ids.Refused, "reserve exhausted"):
                ids.regenerate(namespace, old, ids.serialize(header, grown), ours, mf)

    def test_strings_start_clear_of_pd2r(self):
        pinned = {e["id"] for e in ids.load().of("strings")}
        top = 0
        for path in (REPO / "files/data/local/lng/strings").glob("*.json"):
            top = max([top, *(r["id"] for r in json.loads(path.read_text("utf-8-sig"))
                              if isinstance(r.get("id"), int) and r["id"] not in pinned)])
        self.assertLess(top + 100, ids.STRING_START)

    def test_the_shipped_manifest_keeps_the_scheme(self):
        manifest = ids.load()
        self.assertEqual((manifest.reserve, manifest.string_start), (16, 60000))
        self.assertTrue(all("file" in e for e in manifest.of("strings")), "D2R does not load pd2rx-custom.json (#913)")


class MonstatsFiller(unittest.TestCase):
    """A monstats filler is its own family (BaseId) and links MonStatsEx to one harmless monstats2 row: the D2RLoader
    1.4.1 table loader refuses a blank BaseId and the modkit a blank MonStatsEx (#917)."""

    HEADER = ["Id", "*hcIdx", "BaseId", "MonStatsEx", "AI"]

    def test_filler_carries_its_own_base_and_the_monstats2_link_and_nothing_else(self):
        self.assertEqual(ids.filler_row(self.HEADER, "monstats", 7),
                         [f"{ids.FILLER}7", "7", f"{ids.FILLER}7", "skeleton1", ""])

    def test_layout_check_accepts_the_linked_filler_and_refuses_a_blank_one(self):
        mf = manifest(namespace="monstats", entries=("amamon1",))
        up = [["A", "0", "A", "a", "x"], ["B", "1", "B", "b", "x"], ["C", "2", "C", "c", "x"]]
        ours = [*up, *(ids.filler_row(self.HEADER, "monstats", i) for i in range(3, 7)),
                ["amamon1", "7", "amamon1", "m", "x"]]
        self.assertEqual(ids.check_table("monstats", "monstats.txt", self.HEADER, up, ours, mf), [])
        for blank in (2, 3):
            broken = [list(r) for r in ours]
            broken[3][blank] = ""
            self.assertTrue(ids.check_table("monstats", "monstats.txt", self.HEADER, up, broken, mf), self.HEADER[blank])

    def test_a_pinned_base_with_no_entry_is_laid_out_with_fillers(self):
        mf = ids.Manifest(4, 60000, {"monstats": 3}, [])
        self.assertIn("monstats", mf.tables())
        up = [["A", "0", "A", "a", "x"], ["B", "1", "B", "b", "x"], ["C", "2", "C", "c", "x"]]
        ours = [*up, *(ids.filler_row(self.HEADER, "monstats", i) for i in range(3, 7))]
        self.assertEqual(ids.check_table("monstats", "monstats.txt", self.HEADER, up, ours, mf), [])
        self.assertTrue(ids.check_table("monstats", "monstats.txt", self.HEADER, up, ours[:-1], mf))

    def test_real_fillers_meet_the_loader_monstats_rules(self):
        """The 1.4.1 loader's monstats rules: a unique nonempty Id, a BaseId and a NextInClass that name an existing
        Id (NextInClass may be empty), and a MonStatsEx that names a monstats2 Id."""
        header, rows = ids.parse_table((REPO / EXCEL / "monstats.txt").read_bytes())
        _, rows2 = ids.parse_table((REPO / EXCEL / "monstats2.txt").read_bytes())
        names = {r[0] for r in ids.ordinal(rows)}
        col = {c: header.index(c) for c in ("BaseId", "NextInClass", "MonStatsEx")}
        fillers = [r for r in rows if ids.is_filler(r)]
        self.assertEqual(len(fillers), ids.RESERVE)
        for r in fillers:
            self.assertEqual(r[col["BaseId"]], r[0])
            self.assertIn(r[col["NextInClass"]], names | {""})
            self.assertIn(r[col["MonStatsEx"]], {r2[0] for r2 in rows2})


if __name__ == "__main__":
    unittest.main()
