import sys
import unittest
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

    def test_body_carries_the_check_output(self):
        self.assertIn("NEED blaze", upstream_sync.pr_body(SHA, "v0.5.0-alpha", 2, "NEED blaze\n"))


if __name__ == "__main__":
    unittest.main()
