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


if __name__ == "__main__":
    unittest.main()
