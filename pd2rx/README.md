# pd2rX

pd2rX is Vincent's build of [PD2 Resurrected](https://github.com/Project-Resurrected/pd2-resurrected) by synpoox (MIT, see
`LICENSE` and `NOTICE.md`). Everything outside this folder is PD2R's; this folder is pd2rX's own.

Decisions: BRODIABLO/Diablo#838 (map), #828 (layering), #839 and #912 (ids; any numbered table may pin new rows since 2026-12-18), #830 (this register).

## Rules

- **Sync:** pd2rX tracks PD2R's `next`. `.github/workflows/upstream-sync.yml` merges it every three hours on a
  `sync/pd2r-<sha>` branch, sets `upstream` in `customizations.toml` to the merged commit, and opens a PR that lands
  as a merge commit (a squash would drop PD2R's history). A clean register check merges it on green; a conflict or
  a NEED waits for a person. A conflict in `mod.json` takes the upstream version with the mod name renamed to pd2rX.
  Reconcile `release.toml` conflicts manually to preserve the Cathedral pack groups.
  A player-facing file the merge adds `PD2Resurrected` to is a NEED. Resolving one: where PD2R now ships a feature pd2rX carried early, take PD2R's files
  and delete that feature's register file; keep every entry PD2R does not ship.
- **Loot filter:** pd2rX ships its own loot filter, so the sync keeps PD2R's `plugin/loot-filter/loot-filter.dll` deleted,
  hashes included, and still brings PD2R's profiles and settings page. Each PD2R commit that changes the DLL gets a
  `loot-filter-update` ticket here: compare the old and new DLL with REA, port what does not conflict with ours, and list
  what was skipped and why. The ticket never holds up a sync.
- **Tables:** PD2R's committed TSV in `files/data/` is the source. Change existing rows in place. A new row in a
  numbered table or a new string id is pinned in `identities.toml` (Identities).
  To restyle a vanilla strings file PD2R does not ship (`item-gems.json`), ship the vanilla file with a pristine copy
  in `pd2rx/vanilla/strings/`: the check takes that copy as the file's baseline, so each changed string needs its
  `kind = "string"` entry and any id vanilla lacks still fails unless pinned. Every change to a PD2R file gets a `[[change]]` entry in the register:
  a `kind = "row"` entry per table row, listing every changed column in `cells` (every filled
  column for a row added to a table that is not numbered); a
  `kind = "string"` entry per string, listing every changed field; a `kind = "file"` entry for any other file, new
  files outside `pd2rx/` included. CI fails a change with no entry (BRODIABLO/Diablo#847).
  pd2rX does not delete PD2R files, except one a `kind = "file"` entry names with `deleted = true` and a `why`
  (BRODIABLO/Diablo#1160); the check then fails if that file exists, and every other deleted PD2R file still fails.
- **Register files:** a PR puts its entries in a new file, `pd2rx/customizations/<topic>.toml` (the entry format is
  in `customizations.toml`'s header). `customizations.toml` holds only `upstream` and that format; never add entries
  to it or to another change's file, so two open PRs never edit the same lines. The check reads every file in the
  folder; ids must be unique across them.
- **Own code:** pd2rX's own plugins, tools and docs live under `pd2rx/`. pd2rX changes PD2R's `plugin/` and `tools/`
  like any other PD2R file: a `kind = "file"` entry per changed or added file. A core-rules change is a rule file under
  `plugin/core-rules/` (skill rules, `item/` rules), following PD2R's `AGENTS.md` "Plugin code".
- **Wiki:** `pd2rx/tools/build_wiki.py` builds the wiki's content file and website from the tables, our corrections and the
  imported wiki text (`pd2rx/docs/wiki.md`). Its output is never committed. Wiki text is part of done: a pull request
  that changes numbers under an explanation, or plugin source or a shipped plugin DLL, changes the text
  under `pd2rx/wiki/` or has a commit line `Wiki: none - <reason>` (`pd2rx/tools/check_wiki.py`, the `Wiki` step of `pd2rx-ci`).

## Identities

A row's position is the ID a save stores (skill, item stat, unique, monster), and PD2R only appends. A pd2rX record
appended after PD2R's last row would be pushed down by PD2R's next append, and saves holding its old ID would then
point at another record. So records that carry a save-bearing ID are pinned in `pd2rx/identities.toml`
(BRODIABLO/Diablo#912). Every new numbered row and string ID goes through this manifest (Vincent, 2026-12-18):

- **Tables** (every numbered table, `ID_COLUMNS` in `pd2rx/tools/identities.py`): `[base]` is PD2R's row count (`Expansion` separators
  excluded) when the namespace was first pinned. 16 generated filler rows (`pd2rx_filler_<id>`, every other cell
  empty except the table's explicit ID column) follow it, and custom IDs run on from `base + 16`. A PD2R append
  replaces the first filler; no later ID moves. The first pin in a table needs a game check that the engine loads
  its fillers inertly (the native filler proof; only the original four tables have one so far).
- **Strings** start at 60000. D2R does not load a separately named strings file, so a pinned string names a PD2R
  strings file in its entry (`file = "item-names.json"`) and sits after PD2R's last record in that file, the file's
  pinned strings in ID order. This is the one exception to "no strings in PD2R's files", for pinned IDs only
  (Vincent, BRODIABLO/Diablo#913). An entry without `file` lives in `pd2rx-custom.json` in the strings folder
  (`files/data/local/lng/strings/`), which only the manifest covers. Any other string added to PD2R's files stays
  refused.
- **The check** (`check_customizations.py`, every run and every sync) fails on a changed PD2R prefix, a key not at its
  pinned ID, an inexact filler, an unpinned row past the last ID, a name, string ID or string Key collision with PD2R,
  an exhausted reserve, or a pinned string not at the end of its named file. Pinned string IDs and Keys are checked
  against PD2R's records only. A custom table row still needs its `kind = "row"` entry.
- **An `itemstatcost` pin** has two companion rules (BRODIABLO/Diablo#995; Vincent approved the first on #913):
  - It moves PD2R's `ItemStatCostRows` in `plugin/common/pd2_engine.h` to the table's new row count. PD2R's
    `test_itemstatcost_rows` ties the constant to the row count and the map stack compare reads stats `0..rows-1`.
    Register it as `itemstatcost-rows-constant` (`kind = "file"`, `contains` the new value, `excludes` the old).
  - The stat's `descpriority` stays below Corrupted's 255: PD2R's `test_tooltip_order` allows no other stat at 255 or above
    (999 failed #913's first push).

  `check_customizations.py` prints `WARN` (exit code unchanged) when the constant differs from the row count or a pinned
  row's `descpriority` is 255 or more.
- **The sync** regenerates a merge conflict that sits only in pinned tables (PD2R's new rows, pd2rX's in-place edits,
  fresh fillers, the pinned rows), and checks the result. It never renumbers: a changed column set or row order, a row
  both sides edited, a collision or an exhausted reserve aborts the merge, and the `upstream-sync` issue says why.
  A failing check leaves the PR for a person. The first custom ID is never moved without Vincent.
- The first allocation is BRODIABLO/Diablo#913's Beacon of Hope (unique, Soul Point stat, strings). The native filler
  proof (a game check that the engine reads the inert rows) gates it. Design and evidence: `pd2rx/docs/beacon-identity.md`.
- A PD2R append to a string file that holds pinned strings can conflict at the file's end; the sync does not resolve it,
  and a person puts PD2R's new records before the pinned ones (the check refuses any other order).

**Rule orders.** A core-rules `PD2R_RULE` order must be unique (`tools/tests/test_rule_registry.py`) and sets the install
sequence. PD2R appends its new rules at the next free order (`InstallShamanResurrection` took 550), so a pd2rX rule
takes the next free order from 10010, in steps of 10, and installs after every PD2R rule. No save stores it.

## Check

```
python pd2rx/tools/check_customizations.py                 # working tree
python pd2rx/tools/check_customizations.py --sync <ref>    # also flag customizations PD2R changed up to <ref>
python -m unittest discover -s pd2rx/tests
```

Each run diffs the tree against the `upstream` tag (or the `--sync` tag) and names every changed row, string or file
outside `pd2rx/` that no entry covers.

A full run reads every entry and changed file and can take minutes, so run it where a slow command may finish. It prints
its progress with the elapsed seconds to stderr, starting with the register rule; stdout holds only the results.

Exit 0 = clean, 1 = FAIL (a customization was lost or unregistered, or a row or string id was added), 2 = NEED (PD2R changed a
row or file pd2rX customizes: review before merging).

## Player changelog

pd2rX keeps its own player changelog, `pd2rx/pd2rXChangelog.md`, apart from PD2R's root `CHANGELOG.md` and
`changelog.d/` (never edit those). The file is newest first with a `## Unreleased` section on top; nobody edits it by
hand. Naming `## Unreleased` after a version at release belongs to BRODIABLO/Diablo#844.

**Fragment format.** A PR that changes what the player sees adds one fragment, `pd2rx/changelog.d/<diablo issue>-<slug>.md`
(lower case, digits, hyphens): an optional `#### <Category>` heading and one plain player-facing sentence under about
100 characters as a `- ` bullet. This is the format of PD2R's `changelog.d/` fragments; details and an example are in
`pd2rx/changelog.d/README.md`.

**The check.** `pd2rx-ci` runs `python pd2rx/tools/check_changelog.py --base origin/<base>` on a pull request: it diffs
the PR (merge base to HEAD) and fails a *customization PR* that adds no new fragment (the README does not count; the
name must match `<n>-<slug>.md`). A PR is a customization PR when it changes
- a PD2R file with a `[[change]]` entry in the register, read from the base and the PR head together, so a PR that
  removes a customization counts too; or
- any `pd2rx/` file that is not exempt.

It is **exempt** when it only changes files that reach no player: under `pd2rx/`, `pd2rx/tools/`, `pd2rx/tests/`,
`pd2rx/changelog.d/`, any `*.md`, `pd2rx/customizations.toml` and `pd2rx/identities.toml`; outside `pd2rx/`, anything under `.github/`,
`tools/` or `docs/` and any `*.md` (CI workflows, PD2R tooling, docs, even when registered), plus any file no register
entry names (the register check above catches an unregistered PD2R change). A PD2R sync PR (it moves `upstream` in the
register) is exempt: PD2R's changelog covers it. A PR that changes nothing the player sees (a refactor, a renumbering)
carries a `Changelog: none` trailer line in one of its commits and is exempt, so the player changelog gets no filler
line. On `push` to `main` and `workflow_dispatch` there is no base branch,
and the check passes. Exit 0 = pass, 1 = FAIL.

**The fold.** The `fold-changelog` job of `pd2rx-ci` runs on every push to `main`, on the `pd2rx` runner, never on PR
code (no checkout `ref:`; job-level `contents: write`, the file's top level stays read-only). It runs `python pd2rx/tools/fold_changelog.py`: each fragment goes to the top of its
category under `## Unreleased` (a bullet with no heading goes under `Changes`, a bullet already listed is skipped), the
fragment is deleted, and the workflow commits the result to `main` with `github.token` (`contents: write`, which starts
no further workflow). It commits only when a fragment was folded. Its own concurrency group serializes folds and the push is retried after a pull with rebase. A
malformed fragment stops the fold before anything is written; fix it by hand on `main`.

```
python pd2rx/tools/check_changelog.py --base origin/main   # what pd2rx-ci runs on a pull request
python pd2rx/tools/fold_changelog.py --dry-run             # print the folded changelog, change nothing
python -m unittest discover -s pd2rx/tests
```

## CI

The checks of `pd2rx-ci.yml` run on GitHub's own machines, which are free for a public repository, in five jobs side by
side. On our PC they shared eight cores with each other, the lanes' builds and the games: 16 of 20 good runs around
2026-12-31 took 46 to 81 minutes, after up to two hours of waiting for a runner.

| Job | Runs |
|---|---|
| `tool-tests` | PD2R's tool tests, ruff |
| `register-tests` | the tests of `pd2rx/tools`, with the private wiki text |
| `register` | the customization register, the player changelog, the wiki check |
| `plugins (1/2)`, `plugins (2/2)` | the plugin build with its ctest checks, half on each machine |
| `ci` | passes when the others did; the one check `merge-on-green.yml` requires |

Each job stops after 45 minutes. The limit is there for a hung step, not to bound a normal run. The jobs that read no
pull request code (`fold-changelog`, `merge-on-green.yml`, `upstream-sync.yml`, the release) still run on our PC.

**What keeps it short** (BRODIABLO/Diablo#2148):

- **The jobs clone the history without its old files** (`filter: blob:none`), or no history at all. The `Compared files`
  step then fetches the old files the register and the wiki check read, all at once.
- **The plugin build is skipped on a pull request that cannot affect it.** `pd2rx/tools/plugin_needed.py` lists what the
  build and its checks never read (the wiki, docs, changelog fragments, the register, test and tool code of `pd2rx/`);
  any other changed path, known or not, runs the build. `pd2rx/tests/test_plugin_needed.py` fails when a check starts to
  read a listed path.
- **A pull request that changes only plugin sources builds only what reads them** (`pd2rx/tools/affected_build.py`): the
  plugins and native checks that are compiled from a changed file, and what depends on those. CMake and the `#include`
  lines say which; nothing is listed by hand. A change to a header many plugins read builds all of those. Any other
  change the build reads (a table, a CMake file, the toolkit pin, a deleted source) builds everything, as `main` always
  does.
- **Two machines share the plugin build** (`affected_build.py --part 1/2`). The script gives each target to one part, about
  as many files to each; a library both need is built twice. A third machine is one more entry in the workflow's `part`.
- **They fetch no large art:** their `sparse-checkout` leaves out `art/`, `files/data/hd/` and the map tiles, but for what
  `plugin_needed.READ` names. The test jobs fetch everything: a test that lists a missing folder would pass on nothing.
- **What the build never reads starts none** (`pd2rx/tools/plugin_needed.py`): the wiki, docs, most art and sound, release
  files and the other workflows. Add a folder there only when the whole build passes without it.
- **Four at once in a job:** test processes, compiled files and ctest checks, one for each core of GitHub's machine. A local
  run keeps to two; the reason is in `run_tests.py`.
- **One process reads many files of a commit:** `git cat-file --batch` (`pd2rx/tools/git_blobs.py`), and a test that needs a
  Git repository copies one made once (`seeded` in `pd2rx/tests/git_fixture.py`). A process start costs 0.3 to 0.6 s at
  100% CPU, so use both in new code.

Every test runs in every CI run. `run_tests.py --proofs DIR --skip-unchanged` (`pd2rx/tools/proofs.py`) and
`pd2rx/tools/kept_build.py` need a folder that outlives the run, so CI, which starts on a new machine each time, no
longer uses them.

**No step is skipped because the pre-push gate ran.** A branch push runs only the gate's quick checks, so a pull request's
CI run is the only full one. Nor does a full gate run stand in for CI after a push to `main`: its record of passed trees
stays in the pushing clone; a `--no-verify` push or a commit made on GitHub never meets the gate; and the gate skips the
plugin step when the push changes nothing the build reads.

**A timeout reports `cancelled`, and no workflow reports that:** `merge-on-green.yml` acts only on a successful run. For a
marked PR the orchestrator's merge wait covers it: the wait ends by itself after about 113 minutes, longer than one job,
prints the PR's state (`final: OPEN ...`), and the orchestrator then reads the CI run.

## Local pre-push gate

What a push runs depends on the branch it goes to:

- **Any branch but `main`: the quick checks only** (`ci_local.py --quick`): the layout ratchet
  (`tools/tests/test_layout.py`), the rule registry, the player changelog, ruff and the wiki check. `pd2rx-ci` runs every
  step before a pull request merges, so the push does not repeat the tool tests, the customization
  register or the plugin build, and never waits for the build lock.
- **`main`: the full gate**, because CI runs there only after the code is in.

The full gate, `pd2rx/tools/ci_local.py`, runs the steps of those four jobs on your machine, in the workflow's order
and with its commands: tool tests, ruff, the register tests and check, the player changelog check, the wiki check, and the plugin
build and tests (`plugin/build.ps1 -Tests`). The plugin step runs only when the pushed range changes something the
build reads (`pd2rx/tools/plugin_needed.py`), or with `--full`. The run stops at the first failing step and prints its name and output
(`FAIL <step>`). `pd2rx/tests/test_ci_local.py` parses `.github/workflows/pd2rx-ci.yml` and fails when the workflow's steps,
their order or their commands differ from `ci_local.py`'s, so the two cannot drift: change both in one PR. The
workflow's machine setup (`SETUP_STEPS`) is replaced by checks in `ci_local.py` that fail
with the fix.

**One-time setup.** `core.hooksPath` lives in the repository's shared config, so one `git config` in the pd2rX clone
covers the main checkout and every lane worktree, present and future (a relative path is read from each worktree's root).
A lane checks it with `git config core.hooksPath` and sets it when it prints anything but `pd2rx/hooks`: an absolute path
makes every worktree run that one checkout's hook, however old it is.

```
git config core.hooksPath pd2rx/hooks
```

A lane never bypasses the hook (`--no-verify`). A push then runs `pd2rx/hooks/pre-push`, a POSIX `sh` script (git runs
it with Git Bash on Windows) that reads git's list of pushed refs, runs `ci_local.py` for each branch with its range,
and refuses the push when a step fails. Branch deletions and tags are not checked.

The gate tests the pushed commit, not the working tree, so uncommitted edits to the files the steps test, even ones made
during the run, can neither fail nor pass a push (BRODIABLO/Diablo#1156):

- A clean checkout at the pushed commit, the usual case, runs in place at no extra cost. When `git status` or `HEAD`
  differs after the run, an edit or commit happened during it: its result does not count and the gate reruns as below.
- A checkout with uncommitted changes, or at another commit, runs on a temporary detached worktree of the pushed commit
  (20 to 40 s to check out), removed afterwards. As in CI, it holds only committed files: the plugin build starts cold
  (CMake fetches its dependencies), and tests that read local-only data such as `pd2-data/` skip.

So push from a clean checkout and leave it alone while the gate runs. The gate's own code (`ci_local.py` and the hook)
always runs from your checkout, and edits to ignored files are not detected. A manual `ci_local.py` run without
`--head` tests the working tree, uncommitted edits included.

A full pass is recorded, so a later push of the same tree skips the steps. A quick pass is not: a push of that tree to
`main` still runs the full gate.

**Quick checks first** (BRODIABLO/Diablo#1569). Before anything slow, a full run checks the layout ratchet, the
rule registry, the player changelog and the machine's needs below, on the pushed commit, so a failure that takes seconds
is not found after the wait and the build. The full steps then run them again: they are still `pd2rx-ci`'s job. A dirty
checkout pays one more temporary checkout for this.

**One plugin build at a time** (BRODIABLO/Diablo#965, #1862). The compiler is the heavy resource the runs share, so only
the "Plugin build and tests" step takes the machine's lock. The other steps read their own checkout (temporary checkouts
and Python's temporary files have unique names, the venv and the toolkit are only read) and run at once with any other
run: a branch push, or a range that changes nothing the plugin build reads, never waits. `ci_local.py` holds an
OS lock on `%SystemRoot%\Temp\pd2rx-ci-local.lock` (`/tmp/pd2rx-ci-local.lock` off Windows; `PD2RX_CI_LOCK` overrides
it) for the build step, whichever worktree or shell it starts from. A second build waits its turn, first come first
served: its ticket is a numbered file in `pd2rx-ci-local.lock.queue` beside the lock. It prints `wait Gate busy` with
the holder's pid, worktree and start time and how many runs are queued ahead. After one hour (`PD2RX_CI_WAIT`, in
seconds) it prints `FAIL Gate busy` and exits 75, and the hook refuses the push. Write no retry loop: push once. The OS
frees the lock and the tickets when their process exits, so a dead holder or waiter blocks nobody. The files stay on
disk, so their presence says nothing. A checkout with an older gate takes the same lock for its whole run, so a plugin
build waits for it; with no ticket, it can also get in ahead of the queue. An edit to the checkout while a run waits
voids it like any other, and the rerun queues again.

**Push without waiting** (BRODIABLO/Diablo#1862). To push from a session that may end before the push does, run this from
the worktree, with the environment a normal push needs (`D2R_TOOLKIT`, and CMake on `PATH` for a push to `main`):

```
python pd2rx/tools/push_detached.py                  # git push -u origin <current branch>
python pd2rx/tools/push_detached.py --status         # this branch's newest one: running, pushed or FAILED
```

It returns at once. The push runs the same hook in its own process (`--no-verify` is refused), waits up to four hours
for a build turn on a push to `main` unless `PD2RX_CI_WAIT` says otherwise, and writes `<record>.log` and
`<record>.exit` (the exit code of `git push`) in `pd2rx-push/` in the git common dir, where any later session can read
them. A record with no exit file whose process is gone is a failed push. The push sends the commit each branch was at
when you ran the tool, which is the commit the gate reads: a commit made meanwhile stays local, and the last line of the
log and of `--status` says so. `--all`, `--mirror` and patterns push by name only, so the tool refuses them. It also
refuses a `source:destination` whose destination does not start with `refs/`: write `HEAD:refs/heads/<branch>`.

**What the machine needs** (the gate says so and fails when one is missing):

- A Python with `numpy==2.5.4`, `Pillow==13.0.0`, `PyYAML==6.0.3`, `scipy==1.18.1` and the `ruff` version `pd2rx-ci.yml` pins, on a path
  without accents: the install tool tests build a `.cmd` file from `sys.executable` and fail on an accented profile path.
  Make one outside the profile, for example `py -3 -m venv C:\pd2rx-venv`, then
  `C:\pd2rx-venv\Scripts\python.exe -m pip install numpy==2.5.4 Pillow==13.0.0 PyYAML==6.0.3 scipy==1.18.1 ruff==0.17.5`, and either set
  `PYTHON=C:\pd2rx-venv\Scripts\python.exe` or leave it unset: the hook uses `$PYTHON`, else `C:\pd2rx-venv\Scripts\python.exe`
  when that file exists, else `py -3`. ruff is never skipped: when it is
  missing or off the pin, the gate fails and names the install command.
- `d2rAI-toolkit` checked out at `toolkit.version`, at `D2R_TOOLKIT` or in a `d2rAI-toolkit` folder beside a parent of the
  checkout, as `plugin/build.ps1` finds it. `ci_local.py` sets `D2R_TOOLKIT` and `PYTHONPATH` to it, as CI does.
- `TEMP` and `TMP` are pointed at `%ProgramData%\pd2rx-ci-local` for the run when the profile path has accents, as CI points
  them at the runner temp.

```
python pd2rx/tools/ci_local.py                 # the branch against origin/main, like a pull request
python pd2rx/tools/ci_local.py --full          # also build the plugins and run their tests
python pd2rx/tools/ci_local.py --quick         # only the quick checks of a branch push
python -m unittest discover -s pd2rx/tests
```
