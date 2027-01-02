import copy
import subprocess
import sys
import tempfile
import unittest
import json
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import merge_on_green  # noqa: E402

SHA = "a" * 40
MOVED = "b" * 40


def pr(**changes):
    base = {
        "labels": ["merge-on-green", "enhancement"],
        "state": "OPEN",
        "main_ci_runs": ["success"],
        "head": SHA,
        "ci_head": SHA,
        "pr_runs": [101, 102],
        "comments": [
            {"body": f"merge-on-green: {SHA}", "author_permission": "admin",
             "created_at": "2026-12-03T10:00:00Z"},
        ],
        "checks": [
            {"name": "ci", "status": "COMPLETED", "conclusion": "SUCCESS"},
            {"name": "Python lint", "status": "COMPLETED", "conclusion": "SUCCESS"},
        ],
    }
    base = copy.deepcopy(base)
    base.update(changes)
    return base


def run_of(conclusion, minute, name="ci", status="COMPLETED", workflow="pd2rx-ci", run=101):
    """A check run as `gh pr view --json statusCheckRollup` returns it; minute None: not started."""
    started = "0001-01-01T00:00:00Z" if minute is None else f"2027-01-01T23:{minute:02d}:00Z"
    return {"__typename": "CheckRun", "name": name, "workflowName": workflow, "status": status,
            "conclusion": conclusion, "startedAt": started,
            "detailsUrl": f"https://github.com/BRODIABLO/pd2rX/actions/runs/{run}/job/7"}


class MergeOnGreenTests(unittest.TestCase):
    def test_older_failed_and_cancelled_runs_give_way_to_a_newer_green_one(self):
        # the shape of BRODIABLO/pd2rX#454 at ad3171371, in the order gh listed it
        checks = [run_of("FAILURE", 30), run_of("CANCELLED", 5), run_of("CANCELLED", 13),
                  run_of("SUCCESS", 47), run_of("SKIPPED", 1, name="fold-changelog")]
        self.assertEqual(merge_on_green.decide(pr(checks=checks)), ("merge", SHA))

    def test_newest_run_that_is_not_green_blocks_after_an_older_green_one(self):
        for newest, reason in ((run_of("FAILURE", 47), "ci concluded failure"),
                               (run_of("CANCELLED", 47), "ci concluded cancelled"),
                               (run_of("", 47, status="IN_PROGRESS"), "ci has not completed"),
                               (run_of("", None, status="QUEUED"), "ci has not completed")):
            for checks in ([run_of("SUCCESS", 30), newest], [newest, run_of("SUCCESS", 30)]):
                self.assertEqual(merge_on_green.decide(pr(checks=checks)), ("skip", reason))

    def test_newest_skipped_ci_run_is_not_covered_by_an_older_success(self):
        checks = [run_of("SUCCESS", 30), run_of("SKIPPED", 47)]
        self.assertEqual(merge_on_green.decide(pr(checks=checks)),
                         ("skip", "the ci check did not succeed on the head"))

    def test_runs_of_different_checks_never_replace_each_other(self):
        for other in (run_of("FAILURE", 30, name="lint"),
                      run_of("FAILURE", 30, workflow="other")):
            self.assertEqual(merge_on_green.decide(pr(checks=[other, run_of("SUCCESS", 47)])),
                             ("skip", f"{other['name']} concluded failure"))

    def test_a_green_manual_run_does_not_hide_a_failed_pull_request_run(self):
        # workflow_dispatch on the PR's branch: same head and names, no changelog or wiki check
        checks = [run_of("FAILURE", 30, name="register"), run_of("FAILURE", 30),
                  run_of("SUCCESS", 47, name="register", run=900), run_of("SUCCESS", 47, run=900)]
        self.assertEqual(merge_on_green.decide(pr(checks=checks, pr_runs=[101])),
                         ("skip", "register concluded failure; ci concluded failure"))

    def test_without_the_run_data_no_run_replaces_another(self):
        checks = [run_of("FAILURE", 30), run_of("SUCCESS", 47, run=102)]
        unread = [dict(check, detailsUrl=None) for check in checks]
        for payload in (pr(checks=checks, pr_runs=[]), pr(checks=checks, pr_runs=None),
                        pr(checks=unread)):
            self.assertEqual(merge_on_green.decide(payload), ("skip", "ci concluded failure"))
        missing = pr(checks=checks)
        del missing["pr_runs"]
        self.assertEqual(merge_on_green.decide(missing), ("skip", "ci concluded failure"))

    def test_an_older_run_still_running_blocks_the_merge(self):
        checks = [run_of("", 30, status="IN_PROGRESS"), run_of("SUCCESS", 47)]
        self.assertEqual(merge_on_green.decide(pr(checks=checks)), ("skip", "ci has not completed"))

    def test_runs_whose_order_cannot_be_told_are_all_judged(self):
        no_time = {k: v for k, v in run_of("FAILURE", 30).items() if k != "startedAt"}
        for older in (run_of("FAILURE", None), run_of("FAILURE", 47), no_time,
                      dict(run_of("FAILURE", 30), startedAt="yesterday"),
                      dict(run_of("FAILURE", 30), startedAt=None)):
            for checks in ([older, run_of("SUCCESS", 47)], [run_of("SUCCESS", 47), older]):
                self.assertEqual(merge_on_green.decide(pr(checks=checks)),
                                 ("skip", "ci concluded failure"))

    def test_check_runs_without_a_workflow_name_never_replace_each_other(self):
        # two apps may each report a "lint"; the rollup does not say which is which
        checks = [run_of("SUCCESS", 47), run_of("FAILURE", 30, name="lint", workflow=""),
                  run_of("SUCCESS", 47, name="lint", workflow="")]
        self.assertEqual(merge_on_green.decide(pr(checks=checks)), ("skip", "lint concluded failure"))

    def test_marked_pr_with_matching_head_merges_on_green_ci(self):
        self.assertEqual(merge_on_green.decide(pr()), ("merge", SHA))

    def test_pr_whose_head_moved_is_not_merged(self):
        action, reason = merge_on_green.decide(pr(head=MOVED, ci_head=MOVED))
        self.assertEqual(action, "skip")
        self.assertIn("moved", reason)

    def test_pr_whose_ci_ran_on_an_older_head_is_not_merged(self):
        self.assertEqual(merge_on_green.decide(pr(ci_head=MOVED))[0], "skip")

    def test_marker_on_an_already_green_head_merges_without_a_ci_run(self):
        self.assertEqual(merge_on_green.decide(pr(trigger="marker", ci_head="")), ("merge", SHA))

    def test_marker_while_ci_still_runs_waits_for_the_ci_trigger(self):
        checks = [{"name": "ci", "status": "IN_PROGRESS", "conclusion": ""}]
        action, reason = merge_on_green.decide(pr(trigger="marker", ci_head="", checks=checks))
        self.assertEqual(action, "skip")
        self.assertIn("not completed", reason)

    def test_marker_on_a_moved_head_is_not_merged(self):
        action, reason = merge_on_green.decide(pr(trigger="marker", ci_head="", head=MOVED))
        self.assertEqual(action, "skip")
        self.assertIn("moved", reason)

    def test_unknown_trigger_is_never_merged(self):
        self.assertEqual(merge_on_green.decide(pr(trigger="schedule"))[0], "skip")

    def test_pr_without_the_label_is_never_merged(self):
        self.assertEqual(merge_on_green.decide(pr(labels=["enhancement"]))[0], "skip")

    def test_pr_without_a_marker_comment_is_never_merged(self):
        self.assertEqual(merge_on_green.decide(pr(comments=[]))[0], "skip")

    def test_marker_from_a_user_without_write_access_is_ignored(self):
        comments = [{"body": f"merge-on-green: {SHA}", "author_permission": "read",
                     "created_at": "2026-12-03T10:00:00Z"}]
        self.assertEqual(merge_on_green.decide(pr(comments=comments))[0], "skip")

    def test_newest_trusted_marker_wins(self):
        comments = [
            {"body": f"merge-on-green: {SHA}", "author_permission": "admin",
             "created_at": "2026-12-03T10:00:00Z"},
            {"body": f"merge-on-green: {MOVED}", "author_permission": "admin",
             "created_at": "2026-12-03T11:00:00Z"},
            {"body": f"merge-on-green: {SHA}", "author_permission": "read",
             "created_at": "2026-12-03T12:00:00Z"},
        ]
        self.assertEqual(merge_on_green.decide(pr(comments=comments))[0], "skip")

    def test_short_sha_is_not_a_marker(self):
        comments = [{"body": f"merge-on-green: {SHA[:12]}", "author_permission": "admin",
                     "created_at": "2026-12-03T10:00:00Z"}]
        self.assertEqual(merge_on_green.decide(pr(comments=comments))[0], "skip")

    def test_red_pending_or_missing_checks_are_not_merged(self):
        red = [{"name": "ci", "status": "COMPLETED", "conclusion": "FAILURE"}]
        pending = [{"name": "ci", "status": "IN_PROGRESS", "conclusion": None}]
        context = [{"name": "ext", "state": "PENDING"}]
        for checks in (red, pending, context, []):
            self.assertEqual(merge_on_green.decide(pr(checks=checks))[0], "skip")

    def test_status_context_success_and_skipped_runs_count_as_green(self):
        checks = [{"name": "ci", "status": "COMPLETED", "conclusion": "SUCCESS"},
                  {"name": "ext", "state": "SUCCESS"},
                  {"name": "docs", "status": "COMPLETED", "conclusion": "SKIPPED"}]
        self.assertEqual(merge_on_green.decide(pr(checks=checks))[0], "merge")

    def test_a_skipped_or_missing_ci_check_is_not_merged(self):
        # pd2rx-ci skips its job on a fork PR: nothing ran, so nothing is green
        skipped = [{"name": "ci", "status": "COMPLETED", "conclusion": "SKIPPED"}]
        other = [{"name": "ext", "state": "SUCCESS"}]
        for checks in (skipped, other):
            self.assertEqual(merge_on_green.decide(pr(checks=checks)),
                             ("skip", "the ci check did not succeed on the head"))

    def test_org_membership_without_write_permission_is_not_trusted(self):
        comments = [{"body": f"merge-on-green: {SHA}", "author_association": "MEMBER",
                     "author_permission": "read", "created_at": "2026-12-03T10:00:00Z"}]
        self.assertEqual(merge_on_green.decide(pr(comments=comments))[0], "skip")

    def test_only_the_owners_marker_is_trusted(self):
        # main takes owner merges only (AGENTS.md): the admin's marker is that merge decision
        for permission, action in (("admin", "merge"), ("maintain", "skip"), ("write", "skip")):
            comments = [{"body": f"merge-on-green: {SHA}", "author_permission": permission,
                         "created_at": "2026-12-03T10:00:00Z"}]
            self.assertEqual(merge_on_green.decide(pr(comments=comments))[0], action, permission)

    def test_red_or_unknown_main_blocks_the_merge(self):
        for runs in (["failure"], ["cancelled", "failure"], ["cancelled"], []):
            self.assertEqual(merge_on_green.decide(pr(main_ci_runs=runs)),
                             ("skip", "main is red"))

    def test_cancelled_newest_main_run_does_not_block_when_the_previous_succeeded(self):
        self.assertEqual(merge_on_green.decide(pr(main_ci_runs=["cancelled", "success"])),
                         ("merge", SHA))

    def test_closed_pr_is_not_merged(self):
        self.assertEqual(merge_on_green.decide(pr(state="MERGED"))[0], "skip")

    MERGE = ["gh", "pr", "merge", "7", "--repo", "o/r", "--squash",
             "--match-head-commit", SHA]
    DISPATCH = ["gh", "workflow", "run", "pd2rx-ci.yml", "--repo", "o/r", "--ref", "main"]
    VIEW = ["gh", "pr", "view", "7", "--repo", "o/r", "--json",
            "closingIssuesReferences,body"]

    def fake_run(self, refs=(), failing=(), view_output=None, body=""):
        calls = []
        payload = {"closingIssuesReferences": [
            {"number": number, "repository": {"name": name, "owner": {"login": owner}}}
            for owner, name, number in refs], "body": body}

        def run(command, **kwargs):
            calls.append(command)
            if command[:3] == ["gh", "pr", "view"]:
                self.assertEqual(kwargs.get("encoding"), "utf-8")
            elif command[:3] == ["gh", "issue", "close"]:
                self.assertEqual(kwargs.get("encoding"), "utf-8")
            failed = any(word in command for word in failing)
            out = json.dumps(payload) if view_output is None else view_output
            out = out if command[:3] == ["gh", "pr", "view"] else ""
            return subprocess.CompletedProcess(command, 1 if failed else 0, stdout=out)

        return calls, run

    def test_failed_dispatch_after_a_merge_is_reported_and_exits_clean(self):
        calls, run = self.fake_run(failing=("workflow",))
        with tempfile.TemporaryDirectory() as folder:
            summary = Path(folder) / "summary.md"
            code = merge_on_green.merge("o/r", 7, SHA, run=run, summary_path=str(summary))
            text = summary.read_text(encoding="utf-8")
        self.assertEqual(code, 0)
        self.assertEqual(calls, [self.MERGE, self.DISPATCH, self.VIEW])
        self.assertIn("merged", text)
        self.assertIn("could not be dispatched", text)

    def test_refused_merge_fails_and_dispatches_nothing(self):
        calls, run = self.fake_run(failing=("merge",))
        self.assertEqual(merge_on_green.merge("o/r", 7, SHA, run=run), 1)
        self.assertEqual(calls, [self.MERGE])

    def test_sync_pr_lands_as_a_merge_commit(self):
        calls, run = self.fake_run()
        self.assertEqual(merge_on_green.merge("o/r", 7, SHA, run=run, method="merge"), 0)
        self.assertEqual(calls[0], ["gh", "pr", "merge", "7", "--repo", "o/r", "--merge",
                                    "--match-head-commit", SHA])

    def test_unknown_merge_method_runs_nothing(self):
        calls, run = self.fake_run()
        self.assertEqual(merge_on_green.merge("o/r", 7, SHA, run=run, method="rebase"), 1)
        self.assertEqual(calls, [])

    def test_merge_closes_the_linked_issue(self):
        calls, run = self.fake_run(refs=[("o", "r", 422)])
        self.assertEqual(merge_on_green.merge("o/r", 7, SHA, run=run), 0)
        self.assertEqual(calls, [
            self.MERGE, self.DISPATCH, self.VIEW,
            ["gh", "issue", "close", "422", "--repo", "o/r"],
        ])

    def test_merge_closes_an_issue_in_another_repository(self):
        calls, run = self.fake_run(refs=[("BRODIABLO", "Diablo", 422), ("o", "r", 9)])
        self.assertEqual(merge_on_green.merge("o/r", 7, SHA, run=run), 0)
        self.assertEqual(calls[3:], [
            ["gh", "issue", "close", "422", "--repo", "BRODIABLO/Diablo"],
            ["gh", "issue", "close", "9", "--repo", "o/r"],
        ])

    def test_no_linked_issue_closes_nothing(self):
        calls, run = self.fake_run()
        self.assertEqual(merge_on_green.merge("o/r", 7, SHA, run=run), 0)
        self.assertEqual(calls, [self.MERGE, self.DISPATCH, self.VIEW])

    def test_unreadable_links_are_a_warning_not_a_failed_merge(self):
        for kwargs in ({"failing": ("view",)}, {"view_output": "not json"}):
            calls, run = self.fake_run(**kwargs)
            with tempfile.TemporaryDirectory() as folder:
                summary = Path(folder) / "summary.md"
                code = merge_on_green.merge("o/r", 7, SHA, run=run, summary_path=str(summary))
                text = summary.read_text(encoding="utf-8")
            self.assertEqual(code, 0)
            self.assertIn("could not be read", text)
            self.assertEqual(calls, [self.MERGE, self.DISPATCH, self.VIEW])

    def merged_summary(self, body, refs=()):
        calls, run = self.fake_run(refs=refs, body=body)
        with tempfile.TemporaryDirectory() as folder:
            summary = Path(folder) / "summary.md"
            code = merge_on_green.merge("o/r", 7, SHA, run=run, summary_path=str(summary))
            text = summary.read_text(encoding="utf-8") if summary.exists() else ""
        self.assertEqual(code, 0)
        return text

    def test_unseen_cross_repository_closing_reference_is_a_warning(self):
        text = self.merged_summary("Closes BRODIABLO/Diablo#926\n\nfixes https://github.com/X/y/issues/3")
        self.assertIn("BRODIABLO/Diablo#926", text)
        self.assertIn("X/y#3", text)

    def test_cross_repository_reference_github_resolved_does_not_warn(self):
        text = self.merged_summary("Closes BRODIABLO/Diablo#926",
                                   refs=[("BRODIABLO", "Diablo", 926)])
        self.assertEqual(text, "")

    def test_part_of_reference_never_warns(self):
        self.assertEqual(self.merged_summary("Part of BRODIABLO/Diablo#926"), "")

    def test_same_repository_reference_is_not_cross_repository(self):
        self.assertEqual(self.merged_summary("Closes o/r#4"), "")

    def test_failed_close_is_a_warning_not_a_failed_merge(self):
        calls, run = self.fake_run(refs=[("o", "r", 422)], failing=("issue",))
        with tempfile.TemporaryDirectory() as folder:
            summary = Path(folder) / "summary.md"
            code = merge_on_green.merge("o/r", 7, SHA, run=run, summary_path=str(summary))
            text = summary.read_text(encoding="utf-8")
        self.assertEqual(code, 0)
        self.assertIn("o/r#422 could not be closed", text)

    def test_workflow_triggers_on_ci_and_marker_comment_on_the_pd2rx_runner(self):
        text = (Path(__file__).resolve().parents[2] / ".github" / "workflows"
                / "merge-on-green.yml").read_text(encoding="utf-8")
        self.assertIn("workflows: [pd2rx-ci]", text)
        self.assertIn("types: [completed]", text)
        self.assertIn("issue_comment:", text)
        self.assertIn("runs-on: [self-hosted, windows, pd2rx]", text)
        self.assertIn("--workflow pd2rx-ci.yml --branch main", text)
        self.assertIn("--commit $info.headRefOid --event pull_request", text)
        self.assertIn("pr_runs", text)
        self.assertIn("pd2rx/tools/merge_on_green.py", text)
        self.assertNotIn("github.event.comment.body }}", text)
        self.assertNotIn("github.head_ref", text)

    def test_command_line_prints_the_decision(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "pr.json"
            path.write_text(json.dumps(pr()), encoding="utf-8")
            result = subprocess.run(
                [sys.executable, "-B", merge_on_green.__file__, str(path)],
                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0)
        self.assertEqual(result.stdout.strip(), f"merge {SHA}")


if __name__ == "__main__":
    unittest.main()
