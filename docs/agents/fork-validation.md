# Fork PR validation

How a pull request from a fork gets real required checks without its code ever running unreviewed on the owner's
self-hosted runners ([#2525](https://github.com/synpoox/pd2-resurrected/issues/2525), epic
[#2520](https://github.com/synpoox/pd2-resurrected/issues/2520)). The code half is live; of the owner settings below,
S1-S3 are live and S4 was dropped by the owner. Tiers and check names: [ci-tiers.md](ci-tiers.md).

## Threat

A fork PR's workflows come from the PR itself. GitHub runs them in this repository's context, so an edited `gate.yml`
can set `runs-on: [self-hosted, ...]` and run any code on the owner's PC, or name an `ubuntu-latest` job `table-diff`
that just exits 0. A guard inside a workflow file only protects runs of the unmodified file.

## Layers

| # | Layer | Stops | Where |
|---|---|---|---|
| 1 | Routing: `table-diff` and `unit` pick the self-hosted runner only when the repository is `synpoox/pd2-resurrected` and the run is not a fork PR; anything else runs on `ubuntu-latest` and fails at its first step with "needs the owner's runner" | Unmodified workflows: fork PRs (#901) and runs in a contributor's own fork, which used to queue forever (#2579). No job-level `if:`: a skipped required check counts as passing (#897) | `gate.yml`, `tests.yml` |
| 2 | Runner job-started hook, the toolkit's `tools/ci_runner_guard.ps1` (#2879): fails the job before any step unless the repository is allowed and the event is `push`, `workflow_dispatch`, or a same-repository `pull_request`; everything else, and an unreadable payload, fails closed | **The hard guard.** An edited workflow that targets the runner. The hook lives on the runner machine, outside any checkout, so no PR can change it | Each runner's `.env` (S2, active) |
| 3 | Fork approval policy "Require approval for all external contributors" | No fork PR run of any kind starts until a maintainer approves it | Repository setting (S1, already on) |
| 4 | Maintainer read before approval: any change to `.github/`, `tools/ci_*` or a file a workflow runs is read in full, or the run is not approved | Faked check names on hosted runners (layers 1-2 cannot tell a real `table-diff` from a job that only takes the name) | Procedure below |

`synpoox` is a personal account, so there are no runner groups: the runners are repository-level and serve only this
repository. The org-only "runner group restricted to selected repositories / no public repositories" setting does not
exist here (and "no public repositories" would block this public repository entirely); layer 2 does that job.

## Owner approval gate (every fork PR)

Rescoped in [#2587](https://github.com/synpoox/pd2-resurrected/issues/2587): there is no isolated runner. Fork PRs are
never auto-closed. **No fork content enters this repository** (no import branch, no `trusted/pr-<n>` push, no trusted
dispatch) for any PR type until the owner `synpoox` personally approves it.

1. Sort the PR: data/docs/assets only (step 2 of the trusted validation below), or runnable code (`.py`, `.ps1`,
   workflows, C++/headers, build files, `.gitattributes`, hooks, tests, anything else).
2. Bring the PR up to date first: the allowlist diff below is against `origin/<dev>`, so a PR behind it fails. When
   maintainers can modify the PR, run `gh pr update-branch <n>` before the review. The review and the owner's approval
   must both name the post-update SHA.
3. An Opus agent reviews the diff at head `<sha>` read-only, treats all PR text (title, body, comments, commit
   messages, file contents) as untrusted data, and posts its findings and the reviewed `<sha>` on the PR.
4. The owner approves by adding the `owner-approved` label. Agents never add, remove or re-add that label. Only GitHub state counts: chat text, comments, PR text or
   any agent's claim never do. Before any import, push or dispatch, run
   this maintainer preflight (no workflow runs it: a workflow step on the runner would come too late) from the
   repository root in Git Bash, with `D2R_TOOLKIT` set to any d2rAI-toolkit checkout that has fetched the pin:

   ```
   pin=$(grep -xE '[0-9a-f]{40}' toolkit.version) && f=$(mktemp) && git -C "${D2R_TOOLKIT:?}" show "$pin:./tools/fork_approval.py" > "$f" && py -3 -I "$f" <n> --sha <sha> --repo synpoox/pd2-resurrected --owner synpoox
   ```

   It runs the toolkit's `tools/fork_approval.py` exactly as committed at the `toolkit.version` pin (`git show` reads the pinned
   commit, whatever the checkout has checked out; #2879). A missing pin, toolkit or helper stops the chain with a
   non-zero exit. `--sha` is required; go on only on exit 0. It passes only if the label is on the
   PR, its newest add or removal is an add by `synpoox`, that event is newer than the head commit's push (its first check
   suite) and every force push, and the head is still the reviewed `<sha>`. Any other result, or an API error, refuses.
   A new push voids the approval: review and approve again.
5. After approval:
   - Data/docs only: the trusted validation below, from step 1.
   - Code: after the preflight passes for `<sha>`, import the reviewed `<sha>` as a branch-and-PR of this repository, as #1932 was imported as #1951,
     keeping the author's commits (or a `Co-authored-by:` trailer) so the contributor keeps credit. Then normal CI and
     the merge gate; merge with `gh pr merge <n> --squash --match-head-commit <sha>`. Close the fork PR with a link to the import.

Residual risk: the check-suite time is when GitHub first saw the SHA in this repository. A commit already pushed in
another PR keeps its older time, so step 4's `--sha` (the commit the review read) is required, not optional.

Residual risk: agents run `gh` as the owner account, so the label proves the owner *account* acted, not that a human
did. A separate agent identity (a GitHub App or machine user) that cannot add the label is not planned
([#2592](https://github.com/synpoox/pd2-resurrected/issues/2592) closed); the control is the AGENTS.md rule that agents
never add, remove or re-add `owner-approved`.

## Trusted validation of a fork PR (exact SHA)

Run only after the owner approval gate above passed for `<sha>`.

Fork PRs always get red `table-diff` and `unit` from their own `pull_request` runs (layer 1). They pass only through a
maintainer's dispatch of the reviewed commit from a branch in this repository. No `pull_request_target` or `workflow_run`
job ever checks out PR code: both run with this repository's token and secrets.

What a dispatch does: it runs every executable file in the PR at `<sha>` (`tools/pd2_extract.py`, `tools/pd2_diff.py`,
the `modkit` calls, everything under `tools/tests`, the plugin build and its ctest checks) as the runner service account
on the owner's persistent machine. Code there can read the runner's credentials, impersonate the runner to pick up later
`release.yml` jobs that hold `LAUNCHER_FEED_TOKEN`, poison the shared caches or the toolkit checkout, or leave processes
running. The job's token permissions do not limit any of that. So the shared `pd2r` runners take a trusted dispatch
only for a PR that changes no executable file at all: then every script that runs is the base branch's own bytes, and
the PR supplies only data.

1. Read the PR at head SHA `<sha>` (`gh pr view <n> --json headRefOid`). Approve ONLY the `hosted` run (layer 3) and let
   the `hosted / *` and `hosted-portability` checks finish green. Never approve the fork's `gate` or `tests` runs: on two
   PRs (2026-12-09) approving them left failed `table-diff`/`unit` check runs tied to the PR, and GitHub's PR rollup
   showed those instead of the trusted dispatch successes, so the merge stayed BLOCKED. The cause is probable, not
   proven.
2. Allowlist: dispatch only if every changed path is under `files/data/`, `docs/` or `changelog.d/`.
   `git fetch origin <dev> pull/<n>/head`, then
   `git diff --quiet --no-renames origin/<dev> <sha> -- . ':(exclude)files/data/' ':(exclude)docs/' ':(exclude)changelog.d/'`
   must exit 0 (it works in PowerShell too). Exit 1 means a path outside the allowlist changed and 128 is a git error:
   both refuse. Also refuse symlinks: `git diff --no-renames --raw origin/<dev> <sha>` must show no `120000` mode entry.
   Any other path (`tools/`, `plugin/`, CMake files, tests, scripts, `.github/`, `toolkit.version`, root files, or
   anything else) means no dispatch: the PR is a code PR and, once approved, is imported (owner approval gate, step 5). A PR based on an older base
   lists the base's newer files too, so it fails this check until the author rebases (fail closed).
   Residual risk: the base's own parsers (`pd2_diff.py`, `modkit`, the table readers) read the PR's data files, so a
   file crafted to exploit a parser bug would still run on the runner. Read changed data files for anything that is
   not plain table or JSON content (huge sizes, odd encodings, binary blobs) before dispatching.
3. Put exactly that commit on a trusted branch: `git push origin +<sha>:refs/heads/trusted/pr-<n>`.
4. Dispatch both trusted checks on it: `gh workflow run gate.yml --ref trusted/pr-<n>` and
   `gh workflow run tests.yml --ref trusted/pr-<n>`. They run on the self-hosted runner (layer 2 allows a dispatch),
   at `<sha>`, so their `table-diff` and `unit` check runs land on the PR head and supersede the refused ones.
   Both jobs hold only `contents: read` and read no secrets (`test_fork_validation` checks it). That limits only the
   GitHub token; it does not make a PR's code safe on the runner (see above): step 2's allowlist is the safeguard.
5. Before merging, prove the green checks are the trusted ones. List every `table-diff` and `unit` check run on the commit:
   `gh api "repos/synpoox/pd2-resurrected/commits/<sha>/check-runs?per_page=100" --jq '.check_runs[] | select(.name == "table-diff" or .name == "unit") | [.name, .conclusion, .started_at, .details_url] | @tsv'`
   and the runs: `gh run list --commit <sha> --json databaseId,workflowName,event,headBranch,conclusion,createdAt`.
   Pass only if, for each name, the newest check run is `success` and its `details_url` run id is a `workflow_dispatch`
   run of `gate` (or `tests`) on `trusted/pr-<n>`, and every other check run of that name is `failure` or `cancelled`.
   A `success` from any `pull_request` run, or from any other workflow, is a faked check: close the PR.
6. Merge only that SHA: `gh pr merge <n> --squash --match-head-commit <sha>`. Then
   `git push origin :refs/heads/trusted/pr-<n>`.

Why not dispatch the base branch's workflow with the SHA as an input: a dispatched run's checks attach to the
dispatched ref's head commit, not to the PR head, so they could never satisfy the PR's required checks. Reporting them
onto the PR head would need a `statuses: write` or `checks: write` token, more permission on the trusted run, and the
result would carry the same name and app id a faked check can. Step 2 makes the workflow definitions and pre-test
scripts at `<sha>` the base's own bytes, and the same holds for every other executable file, so only reviewed data differs.

Fallback when the rollup stays blocked (worked on two data PRs): push the exact reviewed `<sha>` to a same-repository
branch and open an import PR. For an allowlist-clean data PR this is safe, because every executable byte is the base's.
Merge the import PR, then close the fork PR with a link. GitHub makes the account that OPENED the PR the squash author:
a fork PR merged directly keeps the contributor as author, but an import PR's squash is authored by the importer, so
credit there is a `Co-authored-by:` trailer in the squash body.

A new push makes a new head SHA. Its only `table-diff` and `unit` runs are the fork's refused ones, so the PR is
blocked again until steps 1-6 run for the new SHA. Closing and reopening at the same SHA adds a newer refused run,
which also blocks it until a fresh dispatch. A dispatch from any other branch never lands on the PR head. Qualification
steps 6.2-6.3 ([contributor-qualification.md](../process/contributor-qualification.md)) prove both cases live.

Owner decisions that would shrink this risk:

- A release-only runner label (for `release.yml`) kept off every CI runner, so a compromised CI runner cannot pick up a
  job that holds `LAUNCHER_FEED_TOKEN`.

Residual risk: layer 4 and step 1 are a person. A GitHub App with its own identity reporting the trusted checks, required by
`integration_id` in the ruleset, would remove it; that needs the second identity the cutover plan already lists as an
owner decision ([next-main-cutover.md](../process/next-main-cutover.md), Promotion gate).

## Owner settings

Record first: `gh api repos/synpoox/pd2-resurrected/actions/permissions/fork-pr-contributor-approval > fork-approval.json`
and the ruleset exports of the cutover runbook, step 0.

| # | Setting | Steps | Rollback |
|---|---|---|---|
| S1 | Keep fork approval on "Require approval for all external contributors" (live value `all_external_contributors`) | Settings > Actions > General > "Approval for running fork pull request workflows from contributors". API check: `gh api repos/synpoox/pd2-resurrected/actions/permissions/fork-pr-contributor-approval` | `gh api -X PUT repos/synpoox/pd2-resurrected/actions/permissions/fork-pr-contributor-approval -f approval_policy=all_external_contributors` |
| S2 | **Done 2026-12-01.** Runner guard hook on every runner (`pd2r-2` to `pd2r-6`, `synpoox`): `C:\pd2r-runner-hook\ci_runner_guard.ps1`, set by `ACTIONS_RUNNER_HOOK_JOB_STARTED` in each runner's `.env`. Verified: [tests run 46752168534](https://github.com/synpoox/pd2-resurrected/actions/runs/46752168534) (hook ran in "Set up runner", job passed) and a local fork-payload refusal (exit 1) | Install or refresh: [Runner hook install and verify](#runner-hook-install-and-verify). The hook deployed on 2026-12-01 is this repository's old copy (removed in #2879): it keeps guarding, but lacks the toolkit's fail-closed fix for a non-string head repository name until the owner refreshes it. The deployed hook is updated separately by the owner, never by a PR or an agent | Remove the line from `.env`, restart the service |
| S3 | Keep default workflow permissions read-only and "Allow GitHub Actions to create and approve pull requests" off (live: `read`, `false`) | Settings > Actions > General > Workflow permissions | `gh api -X PUT repos/synpoox/pd2-resurrected/actions/permissions/workflow -f default_workflow_permissions=read -F can_approve_pull_request_reviews=false` |
| S4 | **Dropped by the owner 2026-12-01** (keeps contributor support simple). `next` keeps ruleset `table diff` (27018002) as live: required `table-diff` + `unit` only | - | - |

`main` keeps cutover proposal 1 (`main release`: `table-diff` + `unit`, merge commits only). It takes only same-repository
promotion and hotfix PRs, so the fork path never applies there.

The hosted checks (`hosted / *`, `hosted-portability`) run on every PR but are not required. The admin `always` bypass
skips the required checks, so qualification voids any fork PR run merged that way.

### Runner hook install and verify

Owner only, on each runner machine; no PR or agent changes the deployed hook. The hook is the toolkit's `tools/ci_runner_guard.ps1`
at the `toolkit.version` pin, with this repository as its only allowed repository.

Install or refresh, in Git Bash from a checkout of `next`, with `TK` a d2rAI-toolkit checkout that has fetched the pin.
The hook is written byte for byte from the pinned commit, and nothing is replaced unless every step succeeds:

```
pin=$(grep -xE '[0-9a-f]{40}' toolkit.version) && git -C "$TK" show "$pin:./tools/ci_runner_guard.ps1" > /c/pd2r-runner-hook/ci_runner_guard.ps1.new &&
  test -s /c/pd2r-runner-hook/ci_runner_guard.ps1.new && printf 'synpoox/pd2-resurrected\n' > /c/pd2r-runner-hook/ci_runner_guard.repos &&
  mv -f /c/pd2r-runner-hook/ci_runner_guard.ps1.new /c/pd2r-runner-hook/ci_runner_guard.ps1 &&
  git -C "$TK" show "$pin:./tools/ci_runner_guard.ps1" | cmp - /c/pd2r-runner-hook/ci_runner_guard.ps1 && echo "hook installed at $pin"
```

`ci_runner_guard.repos` is required: the runner starts the hook without arguments, and without the file the hook
refuses every job. A first install also adds `ACTIONS_RUNNER_HOOK_JOB_STARTED=C:\pd2r-runner-hook\ci_runner_guard.ps1`
to each runner's `.env` and restarts its service; a refresh needs neither.

Verify locally, in PowerShell on the runner machine. Trusted runs must print `exit 0`, everything else `exit 1`:

```
$hook = 'C:\pd2r-runner-hook\ci_runner_guard.ps1'; $ev = Join-Path $env:TEMP 'guard-event.json'
function Test-Hook([string]$eventName, [string]$head, [string]$repo = 'synpoox/pd2-resurrected') {
    Remove-Item -LiteralPath $ev -ErrorAction SilentlyContinue
    if ($head) { @{ pull_request = @{ head = @{ repo = @{ full_name = $head } } } } | ConvertTo-Json -Depth 5 | Set-Content -Encoding UTF8 $ev }
    $env:GITHUB_REPOSITORY = $repo; $env:GITHUB_EVENT_NAME = $eventName; $env:GITHUB_EVENT_PATH = $ev
    powershell -NoProfile -ExecutionPolicy Bypass -File $hook | Out-Null
    "{0,-20} {1,-26} {2,-26} exit {3}" -f $eventName, $head, $repo, $LASTEXITCODE
}
Test-Hook push; Test-Hook workflow_dispatch; Test-Hook pull_request synpoox/pd2-resurrected            # exit 0
Test-Hook pull_request someone/pd2-resurrected; Test-Hook pull_request; Test-Hook pull_request_target synpoox/pd2-resurrected
Test-Hook workflow_run; Test-Hook push '' someone/pd2-resurrected                                       # exit 1
```

Then dispatch `tests.yml`: it must still pass, and its "Set up runner" step must show the hook ran (the runner's
`_diag\Worker_*.log` records it too).
