"""Keep PR events separate from the self-hosted release runner."""

import unittest
from pathlib import Path

import yaml

WORKFLOWS = Path(__file__).resolve().parents[2] / ".github/workflows"


class PrivilegedJobs(unittest.TestCase):
    def test_only_release_jobs_use_the_self_hosted_runner(self):
        self_hosted = set()
        for path in WORKFLOWS.glob("*.yml"):
            workflow = yaml.load(path.read_text("utf-8"), Loader=yaml.BaseLoader)
            events = workflow["on"]
            with self.subTest(workflow=path.name):
                self.assertNotIn("pull_request_target", events)
                self.assertNotIn("workflow_run", events)
                for name, job in workflow["jobs"].items():
                    if "self-hosted" in job.get("runs-on", ()):
                        self_hosted.add((path.name, name))
                        self.assertLessEqual(set(events), {"workflow_dispatch", "workflow_call"})
                    if job.get("uses") == "./.github/workflows/release.yml":
                        self.assertEqual(path.name, "release-auto.yml")
                        self.assertEqual(events, {"push": {"branches": ["main"]}})
        self.assertEqual(self_hosted, {("release.yml", "build"), ("release.yml", "publish")})


if __name__ == "__main__":
    unittest.main()
