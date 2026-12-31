# Maintainer build, import and release

Moved out of `CONTRIBUTING.md` (#2526; the pin note is condensed): these steps need the owner's PD2 install, self-hosted runner or tokens. Contributors do not need them; see [CONTRIBUTING.md](../../CONTRIBUTING.md).

## Toolkit pin

Bump the pin on purpose, in a commit named `chore: pin d2rAI-toolkit to <sha>`. `D2R_TOOLKIT_STRICT=1` makes a toolkit HEAD that differs from the pin an error (otherwise a warning).

## Updating D2RLoader

Before accepting any loader bump (including a patch within the supported series), compare the pause layouts PD2R
ships with the new loader's copies. The mod overrides these entire files, so upstream changes would otherwise be
masked (#3114).

1. Extract `data/global/ui/layouts/pauselayouthd.json` and
   `data/global/ui/layouts/controller/pauselayouthd.json` from the **new** loader's `d2rloader.mpq` into a scratch
   folder outside the repository. Keep the prior loader's extracted copies for an upstream-to-upstream diff.
2. Diff both new copies against the prior loader's copies and against the matching files under
   `files/data/global/ui/layouts/`. Review all loader-owned fields and widgets, including Recreate Game, background
   art, positions and controller navigation. If the prior copies are unavailable, review the full new-loader-to-mod diff.
3. If either upstream layout changed, re-derive that mod layout from the new loader's copy, then reapply only the
   Loot Filter integration from #3100: the `LootFilter` button with `PausePanelMessage:OpenLootFilter`, its placement
   and controller focus links. Preserve the new loader's other rows, artwork and behavior. Keep extracted loader
   assets out of Git; commit only the resulting mod layouts.
4. Run `python -m unittest discover -s tools/tests -p test_pause_loot_filter.py -v`. These focused checks cover the
   Loot Filter row, retained loader rows and controller focus; they do not compare against the new MPQ.
5. Record the loader version, MPQ SHA-256 and the comparison result for **each** layout in the bump PR, including
   unchanged results and any re-derived changes. Do not accept the bump until both comparisons are reviewed.

## Importing a new PD2 version

Only when PD2 releases a version; the PD2 install in `pd2-baseline.json` is needed. A PD2 frame with no HD art in
`merge/art/` needs [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN/releases) (`realesrgan-ncnn-vulkan`) in the
sibling `..\realesrgan-ncnn-vulkan` or named by `REALESRGAN`, and numpy and Pillow for skill icons.

1. Update `pd2-baseline.json`.
2. From the ticket-branch checkout (the `pd2-import` branch has no `tools/`), run `python tools/pd2_import.py --out <a worktree of the kept pd2-import branch>`, and commit it there. New `merge/art/` PNGs the run writes are committed on the ticket branch.
3. On a ticket branch from the development branch (`default_branch` in `.d2r-project.toml`), run `git diff --binary pd2-import~1 pd2-import | git apply --3way`.
4. Resolve the conflicts and run the gate. The PR diff is the import.

## Release PR

A release starts as a PR that only prepares it (#2447). Nothing in it tags or publishes.

```bash
python tools/prepare_release.py --bump patch|minor|major|X.Y.Z[-suffix] --dry-run   # the plan only
python tools/prepare_release.py --bump patch                                                        # edit the tree
```

It sets the version at every site (`mod.json` version and description, README status, the four
plugin versions in `plugin/CMakeLists.txt` and each `plugin.cpp`), folds `changelog.d/` into `CHANGELOG.md` under
`### <version> (<date>)` with the toolkit's fold (the fragments are deleted; the changelog keeps issue numbers), and
drafts the player notes `release/notes/<version>.md` (the only notes copy) without issue numbers or
links. Edit the draft in the PR: a rerun never overwrites them, and refuses launcher notes that carry `#<n>` or a link.
A keyword bumps the last published version (tag `v<version>` on origin); while `mod.json`'s version is still
unpublished, a rerun keeps it and folds newer fragments into the same section, so reruns are safe. A version that is
already tagged is refused. It also stages `dist/release-stage.toml` to check the package inputs.

The `release-pr` workflow (Actions > release-pr > Run workflow; `dry_run` is on by default) plans it in a read-only
job, then (not on a dry run) runs it on a `release/<version>` branch from `base` (default
`next`) and opens the PR. A rerun while that branch exists merges `base` into it and folds only the new fragments, so
edits made on the branch stay; it never force-pushes. A PR opened by the default `GITHUB_TOKEN` starts no CI: set the `RELEASE_PR_TOKEN` secret (a fine-grained token,
Contents and Pull requests: write on this repository) or close and reopen the PR. Add the release issue to its body.

**Release PR shape** (what #2448 detects): the release commit changes `mod.json`'s version to one with no tag yet, all
version sites agree with it, `CHANGELOG.md` has its `### <version> (` section, `changelog.d/` holds no fragment, and
`release/notes/<version>.md` exists without issue numbers or links. Its title is `chore(release): prepare PD2R
<version>` and the commit carries a `Release-Version: <version>` trailer, but detection reads the tree, not the
message: `python tools/prepare_release.py --detect <base> [--head <ref>]` prints the version or says why it is not a
release (exit 1), also when origin already has the tag `v<version>`. #2448 runs it only on `main` pushes, as
`--detect HEAD^1` on the promotion merge (checkout `fetch-depth: 2`, so the first parent is there; the tag check needs
`origin`). Its arguments and exit code stay as they are. A ticket merged after the preparation
leaves a fragment, so the promotion stops being a release until the PR is prepared again.

**Promotion (after the cutover).** The release PR squash-merges into `next`; the promotion PR `next` -> `main` merges
with a **merge commit** (never squash or rebase), so `main`'s first parent is the last release and the second is the
exact validated `next` commit. Its head SHA is the release candidate: a push to `next` changes it, and `--detect`
refuses it while fragments are pending. After the merge `next` fast-forwards to `main` (or a sync PR), which brings the
release metadata back. Repository settings and rulesets are #2449's; nothing here changes them.

## Release

pd2rX ships through the **pd2rX launcher only**. A release is schema 4 content-addressed packs: there is no complete
archive, no packs-off mode and no standalone MPQ step. Players install and update with the launcher
([player guide](../../pd2rx/docs/install.md)).

> **Pending.** Nothing is published yet: no launcher release, no `catalog` release and no pd2rX content release
> exists, so every URL below that names one returns "not found" until the step that creates it (see
> [Publication order](#publication-order-first-release)).

| What | Where | Made by |
|---|---|---|
| Content: packs `pack-<content_id>.7z`, `release-manifest.json`, `SHA256SUMS`, tag `v<version>` | `BRODIABLO/pd2rX` Releases (pending) | this repository's `release` workflow |
| Launcher installer (`..._x64-setup.exe`), its signature, `latest.json`, Latest | `BRODIABLO/resurrected-launcher` Releases (pending) | the launcher's own release workflow builds a draft, then the owner publishes the draft |
| Catalog `feed.json` | the `catalog` pre-release of `BRODIABLO/resurrected-launcher` (pending) | created once by hand; the `release` workflow's publish job merges each release into it |

`release.toml` holds the destinations: `repos.github = "BRODIABLO/pd2rX"`, `catalog.feed_repo =
"BRODIABLO/resurrected-launcher"`, `catalog.feed_tag = "catalog"` and a `catalog.feed_url` that must equal
`https://github.com/<feed_repo>/releases/download/<feed_tag>/feed.json`. `complete_archive = false`, and the pack groups
(`[packs]`, below) and the 1 GiB pack limit stay as they are. Product ID `pd2rx`, install root `mods/pd2rX` and save
folder `pd2rX` do not change; release IDs are `pd2rx-<version>`.

### Owner setup (once, by the owner)

Credentials stay with the owner: no agent creates or reads them (BRODIABLO/Diablo#1293).

1. **Release token.** Create the fine-grained token `PD2RX_RELEASE_TOKEN`: Contents read and write on `BRODIABLO/pd2rX`
   and `BRODIABLO/resurrected-launcher`, nothing else. It is separate from `PD2RX_SYNC_TOKEN`. Store it as a secret of
   the `release` environment of this repository only (step 2), never as a repository secret.
2. **`release` environment** (Settings > Environments > New environment, before the first run: a job naming a missing
   environment makes an unprotected one): deployment branches "Selected branches and tags", branch `main`, no tag
   pattern; required reviewer the owner, with "prevent self-review" off (one account runs and approves). Add
   `PD2RX_RELEASE_TOKEN` there. Only the `publish` job runs in this environment and reads the token.
3. **Launcher signing secrets.** On `BRODIABLO/resurrected-launcher`, create the `launcher-release` environment
   first (Settings > Environments), then add `TAURI_SIGNING_PRIVATE_KEY` and `TAURI_SIGNING_PRIVATE_KEY_PASSWORD`
   there, not as repository secrets (see launcher-signing.md in that repository's release docs). Installer
   and updater signatures must keep using the same key. Without the secrets the launcher workflow skips the build and
   still reports success.
4. **Repository variables** of this repository (Settings > Secrets and variables > Actions > Variables):
   - `D2R_GAME`: the 3.4 D2R folder that holds `D2RLoader.exe`, which must be the `[d2rloader] version` of `release.toml`
     (the workflow's `MODKIT_GAME` comes from it). Its `D2R.exe` must be the build of `release.toml` `[game]`: it is the
     only one the launcher accepts, and the first step stops the release on another build;
   - `RESURRECTED_VALIDATE_RELEASE`: the launcher's validator, built from launcher tag `launcher-v0.2.1` or later (an
     older build refuses schema-4 manifests) in that checkout's `src-tauri` with
     `cargo build --locked --release --example validate-release`; point the variable at
     `src-tauri/target/release/examples/validate-release.exe` in that checkout and keep the checkout (use the exe where
     it was built, unless the launcher documents it as relocatable). The build job (the toolkit's `release_validate.py`) and
     the publish job (`github_release.py --assets`) both run it;
   - `D2R_TOOLKIT`: the d2rAI-toolkit checkout (its `d2r-data/` cache is reused; each job runs against the commit
     `toolkit.version` pins, in its own worktree under `<PD2R_CACHE>\toolkit`, made by `.github/actions/pin-toolkit`, so
     the checkout itself is only fetched, never moved);
   - `PD2R_CACHE`: the runner's cache folder (the gate's extracts, the toolkit worktrees, and about 12 GB of PD2R's map art
     for `pd2rx/tools/release_art.py`; unset, the runner's tool cache is used);
   - `PD2R_PD2_INSTALL`: the PD2 folder the gate extracts from.
5. **Runner.** The release runs on a self-hosted Windows runner with the labels `self-hosted, windows, pd2rx`
   (Settings > Actions > Runners; the VINCEPC runners carry `pd2rx`; add the label when `config.cmd` asks). It needs the
   PD2 install `pd2-baseline.json` pins, Python 3.13 with `py`, CMake and Visual Studio, and 7-Zip. The repository is
   public, so Settings > Actions > General > "Fork pull request workflows from outside collaborators" must stay on
   "Require approval for all external contributors": a fork's PR could otherwise edit a workflow to run on this runner.
   Read a fork PR's workflow changes before approving its run. Each runner also needs the job-started hook, the
   toolkit's `tools/ci_runner_guard.ps1` (set in its `.env`; install, refresh and verify: [Runner hook install and verify](../agents/fork-validation.md#runner-hook-install-and-verify)),
   which refuses fork PRs and any other untrusted run before a step starts. See [fork validation](../agents/fork-validation.md)
   and [CI tiers](../agents/ci-tiers.md).
6. **Catalog release.** Once, by hand:

   ```bash
   gh release create catalog -R BRODIABLO/resurrected-launcher --prerelease --latest=false --title "Catalog feed" --notes "The launcher's catalog feed."
   ```

   It must stay a public pre-release that is never Latest, so it never takes the place of the launcher's own Latest
   (the launcher's self-update reads `releases/latest/download/latest.json`).

A setup gap fails early with a message that names the fix: the build job's first step checks `D2R_GAME`,
`RESURRECTED_VALIDATE_RELEASE` and `D2R_TOOLKIT`, the bootstrap gate checks the catalog release,
and the publish job's first step checks that the token exists, that `catalog.feed_repo` is
`BRODIABLO/resurrected-launcher`, and that the token can write to both repositories.

### Publication order (first release)

Order matters: the precheck needs a launcher release that reads packs, the gate needs the `catalog` release, and a
player can only install what the feed recommends. The owner performs each step.

1. **Owner setup** above.
2. **Launcher release** on `BRODIABLO/resurrected-launcher`: push the tag `launcher-v<version>` where `<version>` is
   the version in the launcher's `src-tauri/tauri.conf.json`, after adding the release notes file `<version>.md` under that repository's release notes folder (the workflow
   requires it). The workflow builds the signed installer, its `.sig` and `latest.json` and creates a **draft** release;
   it never publishes it. The owner opens the draft and clicks Publish, which makes it Latest (pending). It must be at least
   `catalog.min_launcher_version` of `release.toml`; the release workflow's precheck refuses otherwise.
3. **`catalog` pre-release** (owner setup step 6).
4. **Bootstrap content release**: dispatch `release` from `main` with `dry_run` on and `bootstrap` on, read the
   result, then run it again with `dry_run` off and `bootstrap` on. Approve the `publish` job in the `release`
   environment when GitHub asks. This builds every pack (about 59 packs, 2.45 GB compressed for the Moonlit Cathedral
   payload) and publishes `v<version>` on `BRODIABLO/pd2rX` (pending).
5. **Verify** that the feed recommends the new release, and that the launcher offers it:

   ```bash
   gh release download catalog -R BRODIABLO/resurrected-launcher -p feed.json -O -
   ```

   The `pd2rx` product's `recommended.release_id` must be `pd2rx-<version>`.

`bootstrap` is for this one run. The gate (`tools/release_bootstrap_gate.py`, step "Bootstrap gate", before any build)
decides from the facts, and refuses instead of guessing:

| Catalog state | `bootstrap` off (default) | `bootstrap` on |
|---|---|---|
| `catalog.feed_url` does not match `feed_repo` and `feed_tag` | refused | refused |
| `catalog` release missing, a draft, or not a pre-release | refused, with the `gh release create` command | refused |
| Feed unreadable: any HTTP error but 404, a timeout, invalid JSON, over 1 MiB, an invalid feed | refused (never bootstraps past an error) | refused |
| Feed missing (404) or no `pd2rx` recommendation | refused: "if this is the first release, set `bootstrap`" | first release: every pack is built |
| Feed recommends `pd2rx` | incremental: the recommended manifest is fetched, its size and SHA-256 are checked against the feed, and it becomes the previous manifest | refused: not a first release |

### Routine incremental release

1. Prepare the release PR ([Release PR](#release-pr)): run `release-pr` with `base` set to the branch the PR targets
   (`main`; the `next` default is PD2R's) or run `tools/prepare_release.py` by hand, and merge it.
2. Dispatch `release` (Actions > release > Run workflow) from `main`. `dry_run` is on by default, so a run you start
   by hand builds, packages and validates and publishes nothing: read it first. Run it again with `dry_run` off to
   publish, leaving `bootstrap` off. Approve the `publish` job in the `release` environment.
3. Check the feed as in step 5 above.

What the workflow does:

- `build` (read-only token): checks the owner's variables, reads the version from `mod.json`, runs the bootstrap gate,
  pins the toolkit, runs the tool tests, builds the plugins, fetches the companions, lays the 2.5D map
  images of PD2R's pinned release (`pd2rx/tools/release_art.py`), builds and validates the mod, adds that release's moving
  liquids, then `prepare_release.py`, `release_precheck.py --config dist/release-stage.toml` (the launcher
  gate: the latest release of the launcher repository must be a `launcher-v*` release at least as new as the config's
  minimum), the toolkit's `stage.py` with the gate's pinned previous manifest, and the launcher's validator on `dist/`.
  Unchanged packs are reused by URL from the release that first published them and checked there before anything
  uploads. An update with unchanged content uploads no pack.
- `publish` (only when `dry_run` is off; `release` environment, `PD2RX_RELEASE_TOKEN`): checks the token first, saves
  the current catalog `feed.json`, refuses an existing tag `v<version>`, then runs the toolkit's
  `github_release.py <version> --assets <dir> --commit <sha>`: draft, upload, verify, public (packs first), then the
  feed step (feed lock, merge into the shared feed, drift recheck, readback, lock removal). The feed as published is
  saved too.
- Content releases take Latest on `BRODIABLO/pd2rX`. That is harmless: no launcher reads that repository's Latest, and
  the previous release is always found through the catalog feed, never through Latest.
- Never delete a published release or pack: a pack's URL may be on any earlier release.

`release-auto` is inert until the repository variable `AUTO_PUBLISH` is set; pd2rX leaves it unset and releases by
manual dispatch ([Automatic publication](#automatic-publication) is PD2R's mechanism, kept as it is).

### Launcher self-update release

A new launcher is a release of `BRODIABLO/resurrected-launcher`, not of this repository: raise `version` in the
launcher's `src-tauri/tauri.conf.json`, add the release notes file `<version>.md` under its release notes folder, merge, and push the tag
`launcher-v<version>`. Its workflow builds the signed installer, `.sig` and `latest.json` into a draft release; the
owner publishes the draft, which makes it Latest, and installed launchers update themselves from
`releases/latest/download/latest.json` (pending). Content releases never touch the launcher's Latest because the
`catalog` release is a pre-release. Release the launcher **before** a content release that needs it: raise
`catalog.min_launcher_version` in `release.toml` only once that launcher is Latest, or the precheck refuses the content
release.

### Versioning

- A content release is `v<version>` on this repository, from `mod.json`'s `version`; its release ID is
  `pd2rx-<version>` and the feed recommends it. `prepare_release.py --bump` moves the version at every site
  ([Release PR](#release-pr)); a version that is already tagged is refused. The first published version is the
  owner's choice at publication time (BRODIABLO/Diablo#844); `main` carries PD2R's version until then.
- The launcher has its own version, `launcher-v<version>`, in the launcher repository.
- `catalog.min_launcher_version` is the oldest launcher that may install this release; raise it only after that
  launcher is Latest.
- A release that breaks saves raises `catalog.save_format_version`, keeps `save_breaking = true` and updates
  `incompatibility_notice` in `release.toml`.

### Retry and recovery

- **A failed `build`** tags and publishes nothing: "Re-run all jobs".
- **A failed `publish` before the release is public** leaves a draft and no tag, and the old catalog in place: "Re-run
  failed jobs" reuses the draft. When a fix is needed, land it, prepare again if it brought a fragment (the version stays)
  and promote again; a draft left by the earlier commit stops that publication, so delete it.
- **The feed merge failed after the release is public.** The tag exists, so a rerun refuses it, and the content is
  already published. Finish only the feed step, from a checkout of the release commit, with the same `dist/` that was
  published (download the `release` artifact of that run, kept 14 days, into `dist/`) and `GH_TOKEN` set to the release
  token:

  ```bash
  py -3 <toolkit>/release/github_release.py <version> --feed dist
  ```

  Add `--init-feed` for the first release only, while the `catalog` release has no `feed.json` yet.

  A run that died inside the feed step (a killed process, a power cut) leaves `feed.lock` on the `catalog` release,
  and every later publish stops with the command that removes it. Delete it only when no other publish is running,
  then run `--feed dist` again:

  ```bash
  gh release delete-asset catalog feed.lock -R BRODIABLO/resurrected-launcher -y
  ```

- **Two publishes at once** cannot mix releases: the `release` concurrency group runs one at a time, and the feed lock
  fails a second publisher.
- **A refused tag.** Never rerun with a bumped version to get past a refused tag.
- **A gate refusal** names its fix (a missing catalog release, a wrong `feed_url`, a feed error). Fix that, then rerun;
  never turn on `bootstrap` to get past an error.

### Catalog rollback

Every publish keeps the feed on both sides as the workflow artifact `catalog-feed` (kept 90 days): `previous-feed.json`
is the catalog as it stood before the release touched it, or `previous-feed.none` when the catalog had no feed yet, and
`published-feed.json` is the feed afterwards. To restore the previous recommendation, download the artifact, put the
previous feed in a folder as `feed.json`, and replace the asset (the owner's token or your own `gh` login with write
access to the launcher repository):

```bash
gh release upload catalog feed.json -R BRODIABLO/resurrected-launcher --clobber
```

Check it with the `gh release download` command above. A rollback changes only which release the launcher
recommends; the content release and its packs stay published. When the artifact holds `previous-feed.none`, the
catalog was empty: delete the asset instead (`gh release delete-asset catalog feed.json -R BRODIABLO/resurrected-launcher -y`),
and the next run is a bootstrap run again. The failed release's tag `v<version>` stays published, so that bootstrap needs a new version.

### Validation commands

```bash
python tools/prepare_release.py --bump patch --dry-run   # the plan only
python tools/prepare_release.py                          # dist/release-stage.toml (and the changelog seed)
python tools/release_precheck.py --config dist/release-stage.toml   # retired converter output, and a launcher release that reads packs
python tools/release_bootstrap_gate.py --bootstrap false            # read-only: prints bootstrap or incremental, or the refusal
# --game: D2RLoader.exe there must be [d2rloader] version, its bytes are pinned in the manifest (#3119)
python <toolkit>/release/stage.py --config dist/release-stage.toml --game DIR --previous-manifest <the gate's URL> --dry-run
python <toolkit>/release/release_validate.py dist     # the launcher's validate-release (RESURRECTED_VALIDATE_RELEASE) on the whole set
python -m unittest discover -s tools/tests            # includes test_release_workflows.py, test_release_packs.py, test_release_bootstrap_gate.py
python pd2rx/tools/check_customizations.py            # the customization register
```

`--previous-manifest` is omitted on a bootstrap. `--dry-run` prints each pack, its size and whether it is new or
reused.

**Packs (#2427).** `release.toml` `[packs]` splits the release into content-addressed packs (manifest schema 4,
toolkit `docs/release.md` "Content-addressed packs"): `core` (tables, strings, companion plugins, loader config: everything no
group matches), `filter-lookups` (the loot filter's tables and sounds), `layouts` (2.5D DS1s, presets, biome and vis JSON), `pd2-tiles` (PD2 DT1s), `shared-art`
(`model_lod_desc.bin` and the textures every 2.5D map uses), one `art-<act>-<tileset>` group per D2R tileset,
`art-pd2assets`, `art-floors` (per-map floors), `art-other` (a tileset not listed yet), `hd-ui`, `release-meta` (`d2rloader/metadata.json`, which carries the
version), `plugins` (the four DLLs this repo builds, byte-reproducible: `tools/check_plugin_repro.py`, #2537) and the six Moonlit Cathedral groups
(`release.toml`, `cathedral-sky` and its siblings). A group over 1 GiB
unpacked splits into `.1`, `.2`, ... A release uploads only the packs whose files changed; the others stay on the
release that first published them, so **never delete a published release**. Packs are content-addressed: a pack's URL
may be on any earlier release, and the launcher fetches only the packs that hold files it is missing or that changed,
so a player who skipped versions still downloads only what differs. `catalog.loader_versions` (#3119) pins the one supported D2RLoader build
(`release-rehearsal.md`, Loader). A manifest over 8 MiB is allowed (launcher 0.2.0 reads up to 64 MiB); the toolkit's packaging
only warns, since launchers 0.1.9 and older then show a refresh error for every product until they self-update.

**Death Summary (#3452).** pd2rX ships its own build of the plugin (`0.1.0-alpha.2.pd2rx.1`, BRODIABLO/Diablo#1439);
the rest of this paragraph describes PD2R's binary, except the hash, path and notice checks, which stay the same.
Ship the reviewed binary from [d2r-tools #619](https://github.com/Project-Resurrected/d2r-tools/pull/619)
and its matching HD layout together. The tested build at `e63ea0b9` has the same tree as the upstream squash
`034bbab4`. Check both SHA-256 values in `companions/manifest.json` against the installed files and the packed
layout. Keep the DLL under `d2rloader/plugins/zz-death-recap.dll` after gameplay plugins, with both notices in
`licenses/death-recap/`. The old release ZIP shares a version string but contains a different DLL.

**Loot filter (#3446).** pd2rX builds its own, Ruff Loot Filter, with the other plugins (BRODIABLO/Diablo#1932). The staged
DLL's product name must be "Ruff Loot Filter", with PyreFly's license in `licenses/ruff-loot-filter/`. The only installed
filter must be `d2rloader/plugins/loot-filter.dll` under the mod. Check both plugin folders. The filter reads
six tables and all sixteen project sound files under `data/`. Verify each managed copy against the packed
member before publication. The loader defaults travel with the project-maintained DPS Counter manifest entry.

Exercise both fresh install and upgrade on a disposable packed player build. Keep the disabled state, selected
profile, edited presets, custom JSON and sound preferences. Check manual rollback, native labels, both
inputs, pickup and restart. Require direct pickup of the indicated item before shipping.

**Launcher migration is a release blocker.** The development installer migrates the previous filter
settings. The launcher preserve list alone cannot rename a file or its TOML section. Before publishing,
verify Update and Repair from a previous installation with a nondefault profile and sound disabled.
Confirm the new filter reads those choices after restart and that exactly one filter loads.
Use the existing attribution and confirm permission independently for every asset.

**Standalone package tooling (#3237), optional.** No workflow step runs `tools/standalone_package.py`: a pd2rX release is
packs only and has no complete archive for it to read. The tool stays in the repository for anyone who builds a
single-MPQ package by hand; it refuses an MPQ of 3.75 GiB (4,026,531,840 bytes) or more, because MPQ v1 ends at 4 GiB.
Nothing publishes its output, and the Moonlit Cathedral payload does not fit it.

## Automatic publication

`release-auto.yml` (#2448) publishes a promotion without a click: on a push to `refs/heads/main` (named, not the
default branch, so `next` as default cannot release) its `detect` job (GitHub-hosted, read-only) passes only when

- the pushed commit is a two-parent merge (a ticket squash merge or direct push is green and publishes nothing),
- `prepare_release.py --detect HEAD^1` accepts it (Release PR shape above; a merge into `main` that is not a release fails red),
- its tree equals its second parent's (exactly the validated `next` commit, nothing added by the merge),
- the version is newer than `HEAD^1`'s (a higher `MAJOR.MINOR.PATCH`, or the same one dropping its `-suffix`), or the same one
  when its release failed before the tag existed,
- tag `v<version>` does not exist on origin (a failed lookup refuses too), and
- `hosted-table-diff` and `hosted-unit` (GitHub Actions app 15368) both concluded `success` on the second parent, the
  promotion PR's exact head. Verify both jobs on its push to `next` before promoting the updated workflow. Until this
  workflow reaches `main`, automatic release detection there still reads `table-diff` and `unit`.

Then it calls `release.yml` on that exact commit (`github.sha` of the push): build, package and validate, and only if
all pass the `publish` job tags, releases (draft, verify, public). `publish` runs in
the `release` environment and runs only for a manual dispatch or a call from `release-auto.yml` on `main`; `build`
has only a read token. `publish` refuses an existing tag again on its own (only a 404 counts as no tag).
Both workflows share the `release` concurrency group, so one release runs at a time. GitHub keeps only the newest
*pending* run per group: if two promotions land while a release runs, the older pending one is cancelled. Promotions
are owner-merged one at a time, so this should not happen; if it does, publish the cancelled version by hand.

**Switch** (repository variable `AUTO_PUBLISH`, Settings > Secrets and variables > Actions > Variables):
unset or any other value, nothing runs (as shipped); `dry-run`, detect, build, package and validate a real promotion
but never publish; `1`, publish. **Off:** delete the variable (or set it to `dry-run`), or
`gh workflow disable release-auto.yml`. Either leaves `release.yml`'s manual dispatch as the recovery path.

**Activation (owner, #2449; nothing here changes settings):**

1. Create the `release` environment before this workflow first runs (a job naming a missing environment makes an
   unprotected one): deployment branches "Selected branches and tags", branch `main`, no tag pattern; required reviewer
   the owner, with "prevent self-review" off (one account runs and approves). It holds the `PD2RX_RELEASE_TOKEN` secret (Owner setup).
2. Dispatch `release` by hand from `main` with `dry_run` on: build and package pass, `publish` is skipped. Dispatch it
   from `next`: `build` is skipped.
3. Set `AUTO_PUBLISH=dry-run`; on the next promotion merge the run detects the version and builds, `publish` is
   skipped. A squash merge into `main` (before the `main release` ruleset) shows `detect` green with "nothing to publish".
4. Set `AUTO_PUBLISH=1` for the first real promotion (#2450).

**Retry and partial publication.** See [Retry and recovery](#retry-and-recovery).
