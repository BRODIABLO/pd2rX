"""Keep PR events separate from the self-hosted release runner."""

import re
import unittest
from pathlib import Path

import yaml

WORKFLOWS = Path(__file__).resolve().parents[2] / ".github/workflows"

# pd2rX's own jobs on its pd2rx runner (BRODIABLO/Diablo#845): each is pinned to BRODIABLO/pd2rX, and the one that runs
# PR code takes no fork PR. merge-on-green runs on workflow_run and issue_comment, with the default branch's code only.
PD2RX_REPO = "github.repository == 'BRODIABLO/pd2rX' && "
PD2RX_TRUST = (PD2RX_REPO + "(github.event_name != 'pull_request' || "
               "github.event.pull_request.head.repo.full_name == github.repository)")
PD2RX_JOBS = {
    ("pd2rx-ci.yml", "ci"): PD2RX_TRUST,
    ("pd2rx-ci.yml", "fold-changelog"): PD2RX_REPO + "github.event_name == 'push' && github.ref == 'refs/heads/main'",
    ("merge-on-green.yml", "merge"): PD2RX_REPO + "(",
    ("upstream-sync.yml", "sync"): "github.repository == 'BRODIABLO/pd2rX'",
}


class PrivilegedJobs(unittest.TestCase):
    def test_only_release_jobs_use_the_self_hosted_runner(self):
        self_hosted = set()
        pd2rx = set()
        for path in WORKFLOWS.glob("*.yml"):
            text = path.read_text("utf-8")
            workflow = yaml.load(text, Loader=yaml.BaseLoader)
            events = workflow["on"]
            with self.subTest(workflow=path.name):
                self.assertNotIn("pull_request_target", events)
                if path.name == "merge-on-green.yml":
                    self.assertNotRegex(text, r"(?m)^\s+ref:")
                    self.assertNotIn("github.head_ref", text)
                    self.assertLessEqual(set(events), {"workflow_run", "issue_comment"})
                else:
                    self.assertNotIn("workflow_run", events)
                for name, job in workflow["jobs"].items():
                    if (path.name, name) in PD2RX_JOBS:
                        pd2rx.add((path.name, name))
                        self.assertIn("pd2rx", job.get("runs-on", ()))
                        self.assertTrue(job.get("if", "").startswith(PD2RX_JOBS[path.name, name]), name)
                    elif "self-hosted" in job.get("runs-on", ()):
                        self_hosted.add((path.name, name))
                        self.assertLessEqual(set(events), {"workflow_dispatch", "workflow_call"})
                    if job.get("uses") == "./.github/workflows/release.yml":
                        self.assertEqual(path.name, "release-auto.yml")
                        self.assertEqual(events, {"push": {"branches": ["main"]}})
        self.assertEqual(self_hosted, {("release.yml", "build"), ("release.yml", "publish")})
        self.assertEqual(pd2rx, set(PD2RX_JOBS))
        self.assertTrue(re.search(r"(?m)^\s+workflows: \[pd2rx-ci\]$", (WORKFLOWS / "merge-on-green.yml").read_text("utf-8")))


if __name__ == "__main__":
    unittest.main()
