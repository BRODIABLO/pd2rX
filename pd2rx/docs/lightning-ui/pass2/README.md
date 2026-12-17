# Lightning UI · Consolidated pass 2

The local implementation is on `codex/lightning-ui` at base `946137f9`. The supplied second ZIP and the final Markdown addendum govern this revision. The cathedral is paused and excluded. All evidence below is offline. No live slot or deployment was used.

## Review and verification

- [Acceptance by correction](ACCEPTANCE.csv) records all 13 corrections and four retained guards. [Screen coverage](UI-COVERAGE.csv) tracks all 31 families, including exclusions and gaps.
- [Changed resources](resources.csv) lists the 3,474 changed destinations, authoring inputs, hashes and native atlas headers. The [source pins](sources.json) include the full library, new correction ZIP, instructions, component donors and Thin fingerprints.
- [Skill receipt](skill-receipt.json) maps each branch, input mode and quality to an atlas slot. [Options states](options-atlases.json) records the native control frames.
- In the Diablo workspace, open `plugin-dev/pd2rx-compendium/testing/runs/20261216-lightning-ui/pass2/index.html` for the 120 previews. They show exported art and example composites. Native text, HUD occlusion, focus, hover transitions and gameplay remain untested.

The effective desktop and controller UI consists of 514 inputs. Apply [pass 2 changes](changes.json) last over the historical candidate and first correction hash lists. The 348 changed entries include nine layouts, 338 sprites and one companion DLL. The remaining 166 files retain their original hashes, including the PROJECT artwork, native animation bindings and gold XP.

Thin is an optional, separate Compendium input set. `pd2rx/lightning-ui/thin.json` maps 3,126 replacement and additional sprites to their exact destinations. Apply that map last over the pinned 3,291-input Thin manifest. Two extra names resolve the missing-card fallback in both qualities. The 3,293 resulting inputs preserve both original bank layouts. The 512 UI files and the exit companion bring the complete offline list to 3,806 destinations. The project companion manifest is checked independently. The previous handoff script only understands the old manifests.

From the pd2rX worktree, the first command requires only Python 3.12. The second also uses Pillow and the pinned local Thin inputs.

```powershell
python -B pd2rx/docs/lightning-ui/verify_corrections.py
$env:PYTHONPATH = 'C:\Workspaces\Diablo\scratch\20261216-lightning-ui\lib'
python -B pd2rx/docs/lightning-ui/verify_corrections.py --diablo C:/Workspaces/Diablo
python -B pd2rx/tools/check_customizations.py
```

The verifier accepts an optional `--candidate-output` with a new scratch filename. It only writes a verified JSON input list. It has no launch, install or Git operations.

## Decisions and boundaries

1. The common source is the 1752 × 1428 Fine Trim sprite. Use the four oriented 16 px exterior runs with 46 px of native corner detail, separating the two horizontal halves at the central jewel. The compiler joins matching rail cross-sections without stretching. It removes neutral backing using chroma and highlight coverage. The 1254 × 1254 normalized charcoal field extends through 112 px blended margins without a second color adjustment. The title/body split on difficulty and the Act IV cover in the Quest Log are registered crops. The common controller backing is stone, with the child panel responsible for trim.
2. Desktop inventory moves the gold button from (429, 1713) to (247, 1711) and the live amount from (487, 1714) to (305, 1712). The bar is (220, 1704, 360, 64). The leftward offset clears the horn in the supplied HUD reference. The native 48 × 49 coin and its hit target move together. Controller retains the (551, 1726, 317, 44) hit box and moves only the amount up two pixels. The field behind the existing controller slot sheet is a passive 1120 × 1878 image at x=144 inside the unchanged parent. Both original and expansion lists include the image. The stash footer, grid, lock, HUD and MapSense are unchanged in position.
3. Thin and native stash surfaces have no background drawings. The new templates preserve every different foreground pixel from each pinned HD card, including the live item or rune source and recipe captions. The 744 records span 477 uniques, 136 set items and 131 runewords. Both ownership states and both qualities yield 2,976 cards. Map navigation keeps I, II, III, IV and U with its native Cube states and handlers. The stored overlay is the final art stage after legacy Compendium generators.
4. Skill art keeps its genuine branch graph, tab edges, functional counter and outer bottom frame. The formerly rotated top quadrant and downward-facing motifs now face up at the same corners. Both parent and per-class separators are gone. Only the dedicated skill footer sprite is cleared. The Quest Log preserves the two live descriptions, Act IV cover, dialogue action and actual quest counts. The controller text frame uses the outer bottom rail to leave room for the description extending to y=1398.
5. Confirmation uses one live Prompt with native Confirm and Dismiss handlers and captions. The duplicate hidden label is gone. The helper resolves the localized quit key via the SDK, moves the prompt only for a matching quit and clears the illustration on other operations. Both controller legends are retained. Options and loot-filter controls now include implicit carousel brackets, slider arrows and knobs, checks, dropdowns, focus and scroll states. Chronicle shares the outer field and clears only its redundant inner layer. Waypoint rows are translucent over the parent material with the native blue symbol retained.

The exit helper remains a standalone client companion. Its source, test and decision record are in the Diablo component home `plugin-dev/pd2rx-compendium/experiments/exit-art`. Version 0.2.0 has SHA-256 `def274ad67f0a0e5ec3ea970fffaafbe09f76c924c105e970599f5a534f9ac4a`. ABI 5 RCDATA 1001, plugin metadata, exports and the SDK mock were checked. Normal prompt restoration, actual captions and the absence of a stale frame on rapid modal transitions require live observation.

## Rebuilding the exports

Use the offline builders in `pd2rx/tools/lightning_ui`. On this machine the session directory is `C:/Workspaces/Diablo/scratch/20261216-ui-pass2`. The scratch inputs are local and subject to pruning. The checked-in baseline alone does not recreate the earlier uncommitted artwork. The `before` snapshot contains the prior candidate and the additional worktree inputs used here. The baseline library, Thin manifest and raw CASC extracts are separate. Keep these inputs if a later rebuild is needed.

1. Set `LIGHTNING_R2` to the expanded `pd2rX-UI-Revamp-Corrections` directory. Put the earlier library's Python dependencies on `PYTHONPATH`. Use an empty output directory outside the worktree.
2. Run `options.py` first with `--source` set to the pre-pass snapshot, `--native` to the session's `options/native`, `--dest` to that output root and `--report` to a scratch JSON file.
3. Run `panels.py` with `--before` set to the snapshot, `--native` to the session's `native` and `--out` set to the same output. It uses the new modal button and checkbox states.
4. Run `skills_quests.py` with `--root` set to the snapshot, `--baseline` set to the expanded original complete library and `--out` set to the same output. Optional `--proof` generates preview images and a receipt.
5. Run `stash.py` with `--diablo` set to the Diablo root, `--native` to the session's `stash/native`, `--worktree` to the worktree and `--output` to that output. Use the worktree for bank layouts and the pre-pass snapshot for earlier native inputs if needed. The separate helper build procedure is in the component's mission file.

## Open checks

The loader warning, plugin row, settings controls, scroll and right-side panels, native TCP/IP screens, Cinematics and Credits controls have concrete resource owners. Separate D2RLoader settings, notification and multiplayer layout files and the referenced party information strips could not be resolved in the inspected archives. These surfaces need targeted live review. The HUD artwork and its gameplay overlays were deliberately left in place. No automatic gameplay acceptance is recorded.
