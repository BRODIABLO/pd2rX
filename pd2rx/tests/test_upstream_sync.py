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


if __name__ == "__main__":
    unittest.main()
