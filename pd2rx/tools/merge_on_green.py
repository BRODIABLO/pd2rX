"""Decide whether the merge-on-green workflow may squash-merge a pull request.

    py -3 -B pd2rx/tools/merge_on_green.py <pr.json>

The workflow (.github/workflows/merge-on-green.yml) gathers one JSON object with
`gh` and passes its path. This script prints one line and always exits 0 for a
decision: `merge <head sha>` or `skip <reason>`. Exit 2: the input is unreadable.

    py -3 -B pd2rx/tools/merge_on_green.py merge <repo> <pr> <head> [squash|merge]

Squash-merges with `--match-head-commit` (a PD2R sync PR, `merge`: a merge commit,
which keeps PD2R's history; pd2rX only), dispatches CI on main, then closes each
issue GitHub links to it (`closingIssuesReferences`). A cross-repository closing
reference in the PR body (`Closes owner/repo#N`) that the job token cannot see is
missing from that list: it gets a warning and a step-summary line, and the
orchestrator closes it (Diablo reconcile_pd2rx_issues). `Part of` never
counts. Exit 1: the merge was refused. A failed dispatch or close is a warning, exit 0.

Input fields:
  labels      label names on the PR
  state       PR state (`OPEN`)
  head        the PR's current head SHA
  trigger     `ci` (a CI run just succeeded, the default) or `marker` (the
              marker comment was just posted; no CI run is involved)
  ci_head     head SHA of the CI run that just succeeded; unused for `marker`
  comments    [{"body", "author_permission", "created_at"}], all PR comments;
              author_permission is the repository permission of the comment's
              author (`gh api repos/<repo>/collaborators/<login>/permission`)
  main_ci_runs  conclusions of the newest completed CI runs on main, newest
              first; `cancelled` runs are skipped (see main_conclusion)
  checks      the PR's status check rollup: check runs (`name`, `workflowName`,
              `status`, `conclusion`, `startedAt`) and status contexts (`state`,
              `context`); a check run also `detailsUrl`
  pr_runs     ids of the head's `pull_request` workflow runs

The marker is the label `merge-on-green` plus the newest comment line
`merge-on-green: <full head sha>` from the repository's owner (admin: pd2rX's
main takes owner merges only, AGENTS.md). The head must still equal that SHA
(the same guard as `gh pr merge --match-head-commit`), pd2rx-ci's `ci` check
must have succeeded on it (a fork PR skips it), every other check must be green,
and main must not be red (Diablo ADR 0008 decision 10). Anything else skips, so the PR is left to the orchestrator.

The rollup lists every check run of the head, older ones included (`gh` reads all
its pages). Of the `pull_request` runs with one workflow and check name, only the
newest by `startedAt` counts (BRODIABLO/Diablo#2312). All of them count, so one
that is not green blocks, while any has not completed or has no start time (`gh`
writes a missing one as year 1), or when they tie for newest.

Only a run whose `detailsUrl` names a run in `pr_runs` takes part: a manual run on
the PR's branch has the same head and names but skips the changelog and wiki
checks, so it never hides a failed one. Without `pr_runs`, nothing is replaced.

This is a copy of My Reimagined's merge_on_green.py
(https://github.com/BRODIABLO/My-Reimagined/blob/main/tools/merge_on_green.py), itself a copy of
Diablo's (BRODIABLO/Diablo#646). Keep the decision rules in step with those files
(the newest-run rule above is pd2rX's own so far).

Both triggers cover the two orders: a marker posted after CI is already green
merges on the `marker` trigger, with no CI rerun; a marker posted while CI runs
skips (a check has not completed) and merges on the `ci` trigger when it ends.
"""

import json
import os
import re
import subprocess
import sys
from datetime import datetime

LABEL = "merge-on-green"
MARKER = re.compile(r"^merge-on-green:[ \t]*([0-9a-fA-F]{40})[ \t]*$", re.MULTILINE)
OWNER = {"admin"}
GREEN = {"SUCCESS", "NEUTRAL", "SKIPPED"}
CLOSING_REFERENCE = re.compile(
    r"\b(?:close[sd]?|fix(?:e[sd])?|resolve[sd]?)\b:?[ \t]+"
    r"(?:https://github\.com/)?([\w.-]+/[\w.-]+)(?:#|/issues/)(\d+)", re.IGNORECASE)
RUN_ID = re.compile(r"/actions/runs/(\d+)/")
OWN_CHECK = "Merge on green"
REQUIRED_CHECK = "ci"


def marked_sha(comments):
    """The SHA from the newest marker comment by the owner."""
    trusted = [c for c in comments if c.get("author_permission") in OWNER]
    for comment in sorted(trusted, key=lambda c: c.get("created_at", ""), reverse=True):
        found = MARKER.findall(comment.get("body") or "")
        if found:
            return found[-1].lower()
    return None


def cross_repo_closing_references(body, repo):
    """(repo, number) for each `Closes owner/repo#N` in the PR body that names another repo.

    `Part of owner/repo#N` is not a closing keyword and never matches.
    """
    found = []
    for name, number in CLOSING_REFERENCE.findall(body or ""):
        ref = (name, int(number))
        if name.lower() != repo.lower() and ref not in found:
            found.append(ref)
    return found


def main_conclusion(pr):
    """Main's state: the newest completed CI run that was not cancelled.

    `pd2rx-ci.yml` cancels superseded runs on main, so a newest run that is `cancelled`
    says nothing about main; the run before it does. None when no run decides.
    """
    for conclusion in pr.get("main_ci_runs", []):
        if conclusion != "cancelled":
            return conclusion
    return None


def check_problem(check):
    name = check.get("name") or check.get("context") or "unnamed check"
    if "state" in check:
        return None if check["state"] == "SUCCESS" else f"{name} is {check['state'].lower()}"
    if check.get("status") != "COMPLETED":
        return f"{name} has not completed"
    if check.get("conclusion") not in GREEN:
        return f"{name} concluded {str(check.get('conclusion')).lower()}"
    return None


def start_time(check):
    """When a check run started; None when it does not say."""
    try:
        moment = datetime.strptime(check.get("startedAt") or "", "%Y-%m-%dT%H:%M:%SZ")
    except (TypeError, ValueError):
        return None
    return moment if moment.year > 1 else None


def newest_runs(runs):
    """The runs of one check that count: the newest, or all when the order cannot be told."""
    times = [start_time(run) for run in runs]
    if None in times or any(run.get("status") != "COMPLETED" for run in runs):
        return runs
    return [run for run, time in zip(runs, times) if time == max(times)]


def run_id(check):
    """The workflow run a check run belongs to, as text; None when it does not say."""
    found = RUN_ID.search(check.get("detailsUrl") or "")
    return found.group(1) if found else None


def judged_checks(checks, pr_runs):
    """The checks that count, one list per check.

    Only check runs of `pr_runs` with the same workflow and name replace each other;
    every other run and every status context stands alone.
    """
    pull_request_runs = {str(run) for run in pr_runs or []}
    grouped = {}
    for index, check in enumerate(checks):
        workflow = check.get("workflowName")
        replaceable = workflow and "state" not in check and run_id(check) in pull_request_runs
        key = (workflow, check.get("name")) if replaceable else index
        grouped.setdefault(key, []).append(check)
    return [newest_runs(runs) for runs in grouped.values()]


def decide(pr):
    if LABEL not in pr.get("labels", []):
        return "skip", f"no {LABEL} label"
    if pr.get("state") != "OPEN":
        return "skip", f"PR is {str(pr.get('state')).lower()}"
    head = (pr.get("head") or "").lower()
    verified = marked_sha(pr.get("comments", []))
    if verified is None:
        return "skip", "no marker comment from the owner"
    if head != verified:
        return "skip", f"head {head[:12]} moved past the verified {verified[:12]}"
    if pr.get("trigger", "ci") not in ("ci", "marker"):
        return "skip", f"unknown trigger {pr.get('trigger')}"
    if pr.get("trigger", "ci") == "ci" and (pr.get("ci_head") or "").lower() != head:
        return "skip", "the CI run was not for the current head"
    if main_conclusion(pr) != "success":
        return "skip", "main is red"
    checks = [c for c in pr.get("checks", []) if c.get("name") != OWN_CHECK]
    if not checks:
        return "skip", "no checks on the head"
    judged = judged_checks(checks, pr.get("pr_runs"))
    problems = [p for runs in judged for p in map(check_problem, runs) if p]
    if problems:
        return "skip", "; ".join(problems)
    if not any(all(c.get("name") == REQUIRED_CHECK and c.get("conclusion") == "SUCCESS" for c in runs)
               for runs in judged):
        return "skip", f"the {REQUIRED_CHECK} check did not succeed on the head"
    return "merge", head


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    try:
        with open(argv[1], encoding="utf-8-sig") as handle:
            pr = json.load(handle)
        action, detail = decide(pr)
    except (OSError, ValueError, AttributeError) as error:
        print(f"merge-on-green: cannot read input: {error}", file=sys.stderr)
        return 2
    print(f"{action} {detail}")
    return 0


def warn(message, summary_path):
    print(f"::warning::{message}")
    if summary_path:
        with open(summary_path, "a", encoding="utf-8") as handle:
            handle.write(f"### Merge on green\n\n{message}\n")


def merge(repo, pr_number, head, run=subprocess.run, summary_path=None, method="squash"):
    """Merge the PR (`method`: squash or merge), dispatch CI on main, then close its linked issues.

    A merge made with GITHUB_TOKEN does not trigger CI on main; a dispatch does.
    The merge refusing is an error (returns 1). The dispatch failing after a
    merge is reported as a warning and a step summary line, and returns 0: the
    PR merged, so the job stays green. So is a failure to read the PR body or to
    close a linked issue: a squash merge does not close it, so it is closed here.
    """
    if method not in ("squash", "merge"):
        print(f"unknown merge method {method!r}.", file=sys.stderr)
        return 1
    merged = run(["gh", "pr", "merge", str(pr_number), "--repo", repo, f"--{method}",
                  "--match-head-commit", head])
    if merged.returncode != 0:
        print("gh pr merge refused.", file=sys.stderr)
        return 1
    dispatched = run(["gh", "workflow", "run", "pd2rx-ci.yml", "--repo", repo, "--ref", "main"])
    if dispatched.returncode != 0:
        message = (f"PR #{pr_number} merged, but CI could not be dispatched on main. "
                   "Run `gh workflow run pd2rx-ci.yml --ref main` by hand.")
        warn(message, summary_path)
    view = run(["gh", "pr", "view", str(pr_number), "--repo", repo, "--json",
                "closingIssuesReferences,body"], capture_output=True, text=True, encoding="utf-8")
    try:
        if view.returncode != 0:
            raise ValueError(view.returncode)
        data = json.loads(view.stdout)
        issues = [(f'{ref["repository"]["owner"]["login"]}/{ref["repository"]["name"]}',
                   ref["number"])
                  for ref in data["closingIssuesReferences"]]
        body = data.get("body") or ""
    except (ValueError, KeyError, TypeError):
        warn(f"PR #{pr_number} merged, but its linked issues could not be read; close "
             "them by hand.", summary_path)
        return 0
    # The job token is scoped to this repository and cannot see a private repository's
    # issues, so GitHub leaves their closing references out of closingIssuesReferences
    # (BRODIABLO/Diablo#926). Name each one; the orchestrator closes them after the merge.
    seen = {(name.lower(), number) for name, number in issues}
    for issue_repo, number in cross_repo_closing_references(body, repo):
        if (issue_repo.lower(), number) not in seen:
            warn(f"PR #{pr_number} merged, but its body closes {issue_repo}#{number}, which "
                 "the job token cannot see, so nothing closed it. The orchestrator closes it "
                 "after the merge (reconcile_pd2rx_issues in "
                 f"BRODIABLO/Diablo), or run `gh issue close {number} --repo {issue_repo}` "
                 "by hand.", summary_path)
    for issue_repo, number in issues:
        closed = run(["gh", "issue", "close", str(number), "--repo", issue_repo],
                     capture_output=True, text=True, encoding="utf-8")
        if closed.returncode != 0:
            warn(f"PR #{pr_number} merged, but issue {issue_repo}#{number} could not be "
                 f"closed. Run `gh issue close {number} --repo {issue_repo}` by hand.",
                 summary_path)
    return 0


if __name__ == "__main__":
    if len(sys.argv) in (5, 6) and sys.argv[1] == "merge":
        sys.exit(merge(sys.argv[2], sys.argv[3], sys.argv[4],
                       summary_path=os.environ.get("GITHUB_STEP_SUMMARY"),
                       method=sys.argv[5] if len(sys.argv) == 6 else "squash"))
    sys.exit(main(sys.argv))
