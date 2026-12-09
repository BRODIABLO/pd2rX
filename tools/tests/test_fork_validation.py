"""#2525/#2579: untrusted code never reaches the owner's runner, and table-diff/unit fail closed for it.

The runner's job-started hook is the toolkit's tools/ci_runner_guard.ps1, tested there (#2879)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORKFLOWS = ROOT / ".github/workflows"
UPSTREAM = "synpoox/pd2-resurrected"
TRUST = (f"github.repository == '{UPSTREAM}' && (github.event_name != 'pull_request' || "
         "github.event.pull_request.head.repo.full_name == github.repository)")
PD2RX_TRUST = ("if: github.repository == 'BRODIABLO/pd2rX' && (github.event_name != 'pull_request' || "
               "github.event.pull_request.head.repo.full_name == github.repository)")
SELF_HOSTED = """fromJSON('["self-hosted","windows","pd2r"]')"""


def code(name):
    return re.sub(r"(^|\s)#.*", "", (WORKFLOWS / name).read_text("utf-8"))  # comments may name what code must not use


class PrivilegedJobs(unittest.TestCase):
    def check(self, name, job):
        text = code(name)
        self.assertIn("\n  workflow_dispatch:", text)  # the maintainer's trusted run of a reviewed SHA
        # the trusted run holds a read-only token and no secrets
        self.assertIn("contents: read", text)
        for banned in (": write", "secrets.", "pull_request_target"):
            self.assertNotIn(banned, text)
        body = text.split(f"\n  {job}:\n", 1)[1]
        # an allowlist: only this repository and not a fork PR reaches the runner; anything else lands on ubuntu (#2579)
        self.assertIn(f"runs-on: ${{{{ ({TRUST}) && {SELF_HOSTED} || fromJSON('[\"ubuntu-latest\"]') }}}}", body)
        self.assertIn(f"TRUSTED: ${{{{ {TRUST} }}}}", body)
        # no job-level if: a skipped required check counts as passing (#897, #901)
        self.assertNotRegex(body.split("steps:", 1)[0], r"(?m)^    if:")
        first = body.split("\n      - ", 2)[1]
        self.assertIn("if: ${{ env.TRUSTED != 'true' }}", first)
        self.assertIn("exit 1", first)
        self.assertIn("needs the owner's runner", first)

    def test_gate(self):
        self.check("gate.yml", "table-diff")

    def test_tests(self):
        self.check("tests.yml", "unit")

    def test_dispatches_get_their_own_gate_group(self):
        # a dispatch on trusted/pr-<n> must not cancel or wait on another branch's gate run
        self.assertIn("group: gate-${{ github.event_name == 'pull_request' && github.event.pull_request.number "
                      "|| github.ref_name }}", code("gate.yml"))

    def test_self_hosted_only_behind_the_trust_check(self):
        for path in WORKFLOWS.glob("*.yml"):
            text = code(path.name)
            self.assertNotIn("pull_request_target", text, path.name)  # never PR code with the base's secrets
            for line in re.findall(r"runs-on: *(.*)", text):
                if "self-hosted" in line and path.name in ("gate.yml", "tests.yml"):
                    self.assertIn(TRUST, line, path.name)
                elif "self-hosted" in line and path.name == "pd2rx-ci.yml":  # pd2rX's own CI (BRODIABLO/Diablo#845)
                    self.assertIn(PD2RX_TRUST, text, path.name)
                elif "self-hosted" in line and path.name == "merge-on-green.yml":  # pd2rX's merge on green
                    # workflow_run and issue_comment run the default branch's code, never the PR's: no checkout ref
                    self.assertIn("github.repository == 'BRODIABLO/pd2rX' && (", text, path.name)
                    self.assertNotRegex(text, r"(?m)^\s+ref:", path.name)
                    self.assertNotIn("github.head_ref", text, path.name)
                    self.assertNotRegex(text, r"(?m)^  (pull_request|push):", path.name)
                elif "self-hosted" in line:
                    # release jobs: dispatch only, so a PR can never start them
                    self.assertNotRegex(text, r"(?m)^  (pull_request|push|workflow_run):", path.name)


if __name__ == "__main__":
    unittest.main()
