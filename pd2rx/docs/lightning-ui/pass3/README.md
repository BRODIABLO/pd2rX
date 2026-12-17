# Lightning UI · Pass 3

This revision uses the consolidated R3 handoff and verified native baseline on `codex/lightning-ui` at 946137f9. All evidence is offline. The previous fullscreen session contained Pass 2. The cathedral and its experiments are excluded.

## Review

- [Acceptance](ACCEPTANCE.csv) covers 12 new corrections, 13 retained corrections and four guards. The [checklist](CHECKLIST.md) separates offline verification from attended checks.
- [Screen coverage](UI-COVERAGE.csv) and [JSON coverage](UI-COVERAGE.json) list all 31 families.
- [Resources](resources.csv) records the 3,457 changed destinations, source and output hashes, frame dimensions and 40-byte headers. [Sources](sources.json) pins the package, native extracts, donors and Thin inputs.
- [Controls](buttons.json), [frontend](frontend.json) and [logo measurements](logo-frames.json) record state orders, owner evidence and geometry. The gap value is the first row containing over eight bright flame pixels minus the lowest bright letter row. The overlap test compares projected pixel masks at each coordinate.
- The Diablo workspace contains 41 previews in `plugin-dev/pd2rx-compendium/testing/runs/20261216-lightning-ui/pass3/index.html`. Inventory labels are proxies. Live text, gameplay and input checks remain pending.

## Composition

Apply the [Pass 3 changes](changes.json) after the original candidate, first correction and [Pass 2](../pass2/changes.json) hash lists. The 341 standard changes include 330 sprites and 11 layouts. The resulting 605 entries comprise 603 game files, the unchanged Exit Art companion and the separately checked companion manifest.

The optional Thin set uses `pd2rx/lightning-ui/thin.json` over the pinned 3,291-entry input manifest. The 3,126 overlay assets include 3,116 changed sprites and 10 retained ones. The 3,293 effective Thin files include both bank layouts. Only these two paths override the standard layouts when Thin is present. The combined offline list has 3,895 unique destinations. Earlier fullscreen launch scripts pin obsolete manifests.

## Decisions

1. The restored sculpted cards and shaped Set plaque use recovered donors. The header line at y180 is absent on all eight stash pages, including both sides of the Maps tier buttons. The area below the Set plaque at y369 stays clear. Individual tab borders and the stash footer remain. The 392 × 392 closed Cube and 440 × 400 trim are aligned. Standalone cover origins match the grid at (382,784). Thin keeps its own layouts. The 98 × 196 cell uses the supplied tall artwork with the current native geometry.
2. The inventory retains its storage, charm tint and gold placement. The roses and both gold ornaments at the grid edges are removed for desktop and controller, including Classic. The horizontal slot borders remain intact. Desktop swap tabs span 196 px. Controller tabs follow the 220 px bevel around each 196 px slot. Both retain their native state order and controls.
3. Divider changes use masks of the existing horizontal relief. The 11 × 82 controller CharacterSheet_Divider is vertical and unchanged. Controller WaypointSelectable and WaypointUnselectable now use the row renderer. A substring check in Pass 2 previously sent both to the tab renderer.
4. PROJECT moves down 20 layout pixels on the 0.85-scale selection ribbon and 24 on both pause layouts. The native animation, timing and letter shapes remain intact. All five roster controls move up 26 pixels to y1854 with 120 px center spacing. The original transparent face occupies 504 × 176 at (73,1954) on the selection plate. The visible rule belongs to this plate. A local Create focus ring keeps the original corners. The hidden divider and exit confirmation stay unchanged.
5. Skill Tree selection material, hover tint and median press response from 259 icon pairs drive the common controls. All 26 donor files matched the earlier slot 3 build in read-only inspection. The 118 HD/lowend pairs include 27 focus masks. The controller BuySellBtn HD source remains unresolved, the two-cell HUD level-up sheet lacks a separate disabled cell and the version button shares its press and rest frame. Loader-generated states need live review. The four desktop Cosmetics bindings use their own alias to avoid an overwrite by the Cosmetics generator.

## Verify offline

From the pd2rX worktree, the first two commands use Python 3.12. The full Thin check also uses Pillow and local frozen inputs.

```powershell
python -B pd2rx/docs/lightning-ui/verify_corrections.py
python -B pd2rx/tools/check_customizations.py
$env:PYTHONPATH = 'C:\Workspaces\Diablo\scratch\20261216-lightning-ui\lib'
python -B pd2rx/docs/lightning-ui/verify_corrections.py --diablo C:/Workspaces/Diablo
```

The optional `--candidate-output` argument writes the verified list to a new file. The verifier has no launch, installation or Git operations.

## Rebuild

Keep the local frozen Pass 2 tree, complete library, pinned Thin data and extracted native inputs if rebuilding later. Scratch is subject to pruning. The original Git base alone lacks the earlier local artwork. Use an empty output directory. The R3 package contains the verified shared donors for both environment variables. The generators use Pillow and NumPy.

```powershell
$s = 'C:\Workspaces\Diablo\scratch\20261216-ui-pass3'
$env:LIGHTNING_R2 = $env:LIGHTNING_R3 = "$s\pd2rX-UI-Revamp-Corrections"
$tools = 'pd2rx/tools/lightning_ui'
$dest = "$s\rebuild"
python -B "[object Object]/buttons.py" --source "$s\before" --native "$s\buttons\native" --dest $dest
python -B "[object Object]/frontend_r3.py" --before "$s\before" --native "$s\native" --out $dest --report "$s\frontend-rebuild.json"
python -B "[object Object]/inventory.py" --before "$s\before" --native "$s\inventory\native" --out $dest
python -B "[object Object]/stash.py" --diablo C:/Workspaces/Diablo --worktree "$s\before" --native "$s\stash\native" --output $dest
```
