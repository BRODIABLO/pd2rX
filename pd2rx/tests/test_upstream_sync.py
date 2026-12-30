import sys
import unittest
import unittest.mock
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import upstream_sync  # noqa: E402

SHA = "2b9a1c83adbb8888ef2a60dc20c8efa579dc8905"
REGISTER = '# header\r\n\r\n# The PD2R commit.\r\nupstream = "v0.5.0-alpha"\r\n'


class UpstreamSyncTests(unittest.TestCase):
    def test_set_upstream_replaces_only_the_upstream_line_and_keeps_crlf(self):
        self.assertEqual(upstream_sync.set_upstream(REGISTER, SHA),
                         f'# header\r\n\r\n# The PD2R commit.\r\nupstream = "{SHA}"\r\n')

    def test_set_upstream_ignores_upstream_in_a_comment(self):
        text = '# upstream = "old" is the format\r\nupstream = "v1"\r\n'
        self.assertIn('# upstream = "old"', upstream_sync.set_upstream(text, SHA))

    def test_register_without_upstream_is_an_error(self):
        with self.assertRaises(ValueError):
            upstream_sync.set_upstream("# nothing\r\n", SHA)

    def test_branch_is_named_after_the_short_sha(self):
        self.assertEqual(upstream_sync.branch_for(SHA), "sync/pd2r-2b9a1c83adbb")

    def test_only_sync_branches_count_as_open_sync_prs(self):
        prs = [{"number": 1, "headRefName": "pd2rx/feature"}, {"number": 2, "headRefName": "sync/pd2r-abc"}]
        self.assertEqual([pr["number"] for pr in upstream_sync.open_sync_prs(prs)], [2])

    def test_body_says_whether_the_pr_merges_on_green(self):
        self.assertIn("merges on green", upstream_sync.pr_body(SHA, "v0.5.0-alpha", 0, "OK"))
        self.assertIn("**NEED**", upstream_sync.pr_body(SHA, "v0.5.0-alpha", 2, "NEED x"))
        self.assertIn("**FAIL**", upstream_sync.pr_body(SHA, "v0.5.0-alpha", 1, "FAIL x"))

    def test_rename_mod_renames_both_spellings_and_keeps_the_rest(self):
        data = b'name = "PD2 Resurrected"\r\nfolder = "PD2Resurrected"\r\nversion = "0.8.1-alpha"\r\n'
        self.assertEqual(upstream_sync.rename_mod(data),
                         b'name = "pd2rX"\r\nfolder = "pd2rX"\r\nversion = "0.8.1-alpha"\r\n')

    def test_release_conflict_protects_custom_packs_before_any_write(self):
        patch = unittest.mock.patch.object
        with patch(upstream_sync, "git_bytes", return_value=b"upstream"), patch(upstream_sync, "run") as run, \
             patch(Path, "write_bytes") as write:
            reason = upstream_sync.resolve_conflicts(["mod.json", "release.toml"], "base", SHA)
        self.assertIn("release.toml", reason)
        write.assert_not_called()
        run.assert_not_called()

    def test_release_files_resolve_without_touching_identities(self):
        patch = unittest.mock.patch.object
        with patch(upstream_sync, "git_bytes", return_value=b'{"name": "PD2Resurrected", "version": "9"}') as show, \
             patch(upstream_sync, "resolve_identity_conflicts") as regenerate, \
             patch(upstream_sync, "run") as run, patch(Path, "write_bytes", autospec=True) as write:
            self.assertEqual(upstream_sync.resolve_conflicts(["mod.json"], "base", SHA), "")
        show.assert_called_once_with("show", f"{SHA}:mod.json")
        regenerate.assert_not_called()
        self.assertEqual(write.call_args.args[0].name, "mod.json")
        self.assertEqual(write.call_args.args[1], b'{"name": "pd2rX", "version": "9"}')
        run.assert_called_once_with("git", "add", "mod.json")

    def test_another_conflict_refuses_and_writes_nothing(self):
        patch = unittest.mock.patch.object
        with patch(upstream_sync, "git_bytes", return_value=b"PD2Resurrected"), \
             patch(upstream_sync, "resolve_identity_conflicts", return_value="not pinned") as regenerate, \
             patch(upstream_sync, "run") as run, patch(Path, "write_bytes") as write:
            reason = upstream_sync.resolve_conflicts(["mod.json", "plugin/core-rules/socket_rules.cpp"], "b", SHA)
        self.assertEqual(reason, "not pinned")
        regenerate.assert_called_once_with(["plugin/core-rules/socket_rules.cpp"], "b", SHA, None)
        write.assert_not_called()
        run.assert_not_called()

    def test_name_leaks_flag_only_player_files_that_gain_the_name(self):
        before = {"tools/prepare_release.py": 0, "pd2rx/customizations/mod-folder-pd2rx.toml": 9}
        after = {"tools/prepare_release.py": 1, ".github/workflows/release.yml": 1, "docs/README.md": 4,
                 "tools/tests/test_install_target.py": 2, "pd2rx/customizations/mod-folder-pd2rx.toml": 9}
        leaks = upstream_sync.name_leaks(before, after)
        self.assertEqual([line.split(":")[0] for line in leaks],
                         ["NEED .github/workflows/release.yml", "NEED tools/prepare_release.py"])

    def test_body_carries_the_check_output(self):
        self.assertIn("NEED blaze", upstream_sync.pr_body(SHA, "v0.5.0-alpha", 2, "NEED blaze\n"))


RELEASE = """
[repos]
github = "BRODIABLO/pd2rX"
[catalog]
product_id = "pd2rx"
feed_url = "https://github.com/BRODIABLO/resurrected-launcher/releases/download/catalog/feed.json"
feed_repo = "BRODIABLO/resurrected-launcher"
feed_tag = "catalog"
[packs]
complete_archive = false
groups = [
  {name = "cathedral-sky", paths = ["a/storm*"]},
  {name = "cathedral-fx", paths = ["a/", "b/"]},
  {name = "core-art", paths = ["c/"]},
]
"""


class ReleaseContractTests(unittest.TestCase):
    """A PD2R change to the release destinations, complete_archive or the pack groups is flagged, never merged silently."""

    def changes(self, after: str, before: str = RELEASE) -> list[str]:
        return upstream_sync.release_contract_changes(before, after)

    def test_an_unchanged_release_config_is_quiet(self):
        self.assertEqual(self.changes(RELEASE), [])
        self.assertEqual(self.changes(RELEASE + "\n# a comment\n[stage]\nnotes = \"x\"\n"), [])

    def test_a_changed_destination_is_flagged(self):
        for old, new in (('github = "BRODIABLO/pd2rX"', 'github = "Project-Resurrected/pd2-resurrected"'),
                         ('feed_repo = "BRODIABLO/resurrected-launcher"', 'feed_repo = "Project-Resurrected/resurrected-launcher"'),
                         ('feed_tag = "catalog"', 'feed_tag = "catalog-pd2r"'),
                         ("releases/download/catalog/feed.json", "releases/download/catalog/other.json")):
            with self.subTest(old=old):
                lines = self.changes(RELEASE.replace(old, new))
                self.assertEqual(len(lines), 1)
                self.assertTrue(lines[0].startswith("NEED release.toml:"), lines)

    def test_a_removed_destination_is_flagged(self):
        lines = self.changes(RELEASE.replace('feed_tag = "catalog"\n', ""))
        self.assertEqual(len(lines), 1)
        self.assertIn("feed_tag", lines[0])

    def test_complete_archive_turning_on_is_flagged(self):
        lines = self.changes(RELEASE.replace("complete_archive = false", "complete_archive = true"))
        self.assertEqual(len(lines), 1)
        self.assertIn("complete_archive", lines[0])

    def test_pack_group_changes_are_flagged_by_name(self):
        added = RELEASE.replace('  {name = "core-art"', '  {name = "new-art", paths = ["d/"]},\n  {name = "core-art"')
        self.assertIn("new-art", " ".join(self.changes(added)))
        removed = RELEASE.replace('  {name = "cathedral-fx", paths = ["a/", "b/"]},\n', "")
        self.assertIn("cathedral-fx", " ".join(self.changes(removed)))
        edited = RELEASE.replace('["a/storm*"]', '["a/storm*", "z/"]')
        self.assertIn("cathedral-sky", " ".join(self.changes(edited)))
        reordered = RELEASE.replace('  {name = "cathedral-sky", paths = ["a/storm*"]},\n  {name = "cathedral-fx", paths = ["a/", "b/"]},\n',
                                    '  {name = "cathedral-fx", paths = ["a/", "b/"]},\n  {name = "cathedral-sky", paths = ["a/storm*"]},\n')
        self.assertTrue(self.changes(reordered))   # a file that moves group changes both packs

    def test_the_merge_is_checked_against_main_in_main(self):
        patch = unittest.mock.patch.object
        merged = RELEASE.replace("complete_archive = false", "complete_archive = true")
        shown = {"HEAD^1:release.toml": RELEASE.encode(), "HEAD:release.toml": merged.encode()}
        with patch(upstream_sync, "git_bytes", side_effect=lambda *a: shown[a[1]]) as show:
            lines = upstream_sync.release_contract_leaks()
        self.assertEqual(len(lines), 1)
        self.assertEqual([c.args[0] for c in show.call_args_list], ["show", "show"])

    def test_this_repositorys_release_config_has_no_change_against_itself(self):
        text = (Path(__file__).resolve().parents[2] / "release.toml").read_text("utf-8")
        self.assertEqual(upstream_sync.release_contract_changes(text, text), [])
        contract = upstream_sync.release_contract(text)
        self.assertEqual(contract["github"], "BRODIABLO/pd2rX")
        self.assertIs(contract["complete_archive"], False)
        self.assertEqual([g["name"] for g in contract["groups"][:3]], ["cathedral-sky", "cathedral-fx", "cathedral-scene"])


OLD_PIN, NEW_PIN = "a" * 64, "b" * 64
DLL = upstream_sync.FILTER_DLL


def manifest(pin: str | None, recap: str = "1") -> bytes:
    line = f'  "loot_filter_sha256": "{pin}",\n' if pin else ""
    return ('{\n' + line + f'  "death_recap_sha256": "{recap}",\n  "z": 0\n}}\n').encode()


class LootFilterUpdateTests(unittest.TestCase):
    """pd2rX ships its own loot filter: PD2R's DLL stays deleted, and each PD2R update of it gets one ticket."""

    def resolve(self, files: list[str], blobs: dict[str, bytes], own: bool = True):
        patch = unittest.mock.patch.object
        written = {}
        with patch(upstream_sync, "git_bytes", side_effect=lambda *a: blobs[a[1]]), \
             patch(upstream_sync, "own_filter", return_value=own), patch(upstream_sync, "run") as run, \
             patch(Path, "write_bytes", autospec=True, side_effect=lambda p, d: written.update({p.name: d})):
            reason = upstream_sync.resolve_conflicts(files, "base", SHA)
        return reason, written, [c.args for c in run.call_args_list]

    def blobs(self, theirs: bytes) -> dict[str, bytes]:
        path = "companions/manifest.json"
        return {f"base:{path}": manifest(OLD_PIN), f"{SHA}:{path}": theirs, f"HEAD:{path}": manifest(None, "2")}

    def test_a_new_dll_and_its_hash_resolve_to_ours(self):
        reason, written, ran = self.resolve([DLL, "companions/manifest.json"], self.blobs(manifest(NEW_PIN)))
        self.assertEqual(reason, "")
        self.assertEqual(written, {"manifest.json": manifest(None, "2")})
        self.assertIn(("git", "rm", "--quiet", "--", DLL), ran)

    def test_pd2rs_other_changes_in_a_hash_file_survive(self):
        theirs = manifest(NEW_PIN).replace(b'"z": 0', b'"z": 0,\n  "new": 1')
        blobs = self.blobs(theirs)
        blobs["base:companions/manifest.json"] = manifest(OLD_PIN).replace(b'  "z"', b'  "x": 0,\n  "y": 0,\n  "z"')
        blobs[f"{SHA}:companions/manifest.json"] = theirs.replace(b'  "z"', b'  "x": 0,\n  "y": 0,\n  "z"')
        blobs["HEAD:companions/manifest.json"] = manifest(None, "2").replace(b'  "z"', b'  "x": 0,\n  "y": 0,\n  "z"')
        reason, written, _ = self.resolve([DLL, "companions/manifest.json"], blobs)
        self.assertEqual(reason, "")
        self.assertIn(b'"new": 1', written["manifest.json"])
        self.assertNotIn(b"loot_filter", written["manifest.json"])

    def test_a_real_conflict_beside_the_hash_waits_for_a_person(self):
        reason, written, ran = self.resolve([DLL, "companions/manifest.json"], self.blobs(manifest(NEW_PIN, "3")))
        self.assertIn("companions/manifest.json", reason)
        self.assertEqual((written, ran), ({}, []))

    def test_pd2rs_dll_is_kept_while_pd2rx_still_ships_it(self):
        reason, written, ran = self.resolve([DLL], {}, own=False)
        self.assertNotEqual(reason, "")
        self.assertEqual((written, ran), ({}, []))

    def ticket(self, log: str, issues: list[dict], own: bool = True) -> list[tuple]:
        patch = unittest.mock.patch.object
        with patch(upstream_sync, "own_filter", return_value=own), patch(upstream_sync, "gh_json", return_value=issues), \
             patch(upstream_sync, "run", return_value=unittest.mock.Mock(stdout=log)) as run, unittest.mock.patch("builtins.print"):
            upstream_sync.ticket_filter_updates("o/r", SHA)
        return [c.args for c in run.call_args_list if c.args[:3] == ("gh", "issue", "create")]

    def test_a_filter_update_opens_one_ticket_naming_its_commits(self):
        made = self.ticket(f"{'c' * 40}\tfix `beams` for @someone (#12)\n{'d' * 40}\tmore\n", [])
        self.assertEqual(len(made), 1)
        body = made[0][made[0].index("--body") + 1]
        self.assertIn(f"/commit/{'c' * 40}", body)
        self.assertIn(f"/commit/{'d' * 40}", body)
        self.assertIn("`fix 'beams' for @someone (#12)`", body)   # code, so it links no pd2rX issue and pings nobody

    def test_a_commit_already_in_a_ticket_gets_no_second_one(self):
        log = f"{'c' * 40}\tone\n"
        self.assertEqual(self.ticket(log, [{"body": f"see /commit/{'c' * 40}"}]), [])
        made = self.ticket(log + f"{'d' * 40}\ttwo\n", [{"body": f"see /commit/{'c' * 40}"}])
        self.assertNotIn("c" * 40, made[0][made[0].index("--body") + 1])

    def test_no_update_or_no_own_filter_opens_nothing(self):
        self.assertEqual(self.ticket("", []), [])
        self.assertEqual(self.ticket(f"{'c' * 40}\tone\n", [], own=False), [])


if __name__ == "__main__":
    unittest.main()
