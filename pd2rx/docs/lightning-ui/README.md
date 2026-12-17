# Lightning UI

Start with [Pass 6](pass6/README.md), the [acceptance ledger](pass6/ACCEPTANCE.csv) and [31 screen families](pass6/UI-COVERAGE.csv). [Pass 3](pass3/README.md) and [Pass 2](pass2/README.md) are historical inputs. Use the current verifier before preparing a new run.

## Mercenary equipment and hiring

The [mercenary receipt](mercenary.json) tracks four layout inputs, their resulting files and 22 unmodified sprites from pd2rX-Mercenary-Panels-Native-Codex.zip. The equipment overrides retain the Lightning slots, XP and stats. The two native HireMenuPanel layouts keep their selection messages, list offsets and scrolling. Desktop draws the new trim after the original clipping overlay. Controller overrides the trim and keeps a separate focus indicator.

Check both qualities on mouse and controller. Inspect empty and equipped slots, XP progress, costs and gold, selected and focused rows, and scrolling at both ends of the hiring list.

## Vendor C

The [ten inputs](vendor-c.json) use the four supplied sprite pairs unchanged from pd2rX-Vendor-C-Native-Sprites-Codex.zip (ae39a6830075f465de20f5c61e2f26b1ffac45a8d9571c0fa40af3f799346409). The HD layouts extend D2RLoader 1.4.1 (899d6cec1791a97d94997203b4c20afb7b94194a9dc0f2c4540914710668e882). Recheck the loader layouts when upgrading it.

The desktop grid ends at y=1213. The footer starts at y=1214 behind live controls. Controller hides the inherited footer and uses its own backgrounds. Check smith repair and repair all, trade and gambling refresh, the gold amount, item placement and controller focus in both qualities. Offline checks do not exercise live stock refresh or disabled states.

## HUD A and frameless loading

Use the four native files under `replacements/` in `pd2rX-HUD-A-Frameless-Loading-Codex.zip` (SHA-256 `b1db37ea59dad0898e8dc4066d2c91c43cc5fced5450b7e0752261bb9dba73ab`). The [hash list](hud-loading.json) maps their basenames to the exact override paths. Apply them after the earlier passes. The desktop HUD shell replaces the earlier tint. The inherited HD loading layout uses the same ten-stage atlas for both language routes. Controller HUD, dynamic overlays, timings and layouts stay unchanged.

## Character and Skill Tree backgrounds

After Pass 6, remove the Character title rule, its two roses and the bottom flourish on mouse and controller. Retain the central divider, stat rows and perimeter. Skill Tree loses only the mouse title rule. The controller already has plain stone there.

With the Pass 6 donor environment set, run `python -B pd2rx/tools/lightning_ui/panel_trim.py --before <frozen-pass6> --output <separate-directory>`. The [six before and after hashes](panel-trim.json) extend the existing receipts. Run `verify_corrections.py` on the integrated tree.

## Historical first correction pass

The original checkout was missing. Its existing branch codex/lightning-ui was checked out again at 946137f9. All 399 frozen files from the last UI-only test candidate were verified against their original hashes before restoration. Unrecorded local work cannot be reconstructed from those hashes. The cathedral experiments are separate and excluded. The accepted stash footer is preserved.

## Review

- ACCEPTANCE.csv tracks C01 through C10. The current results are offline only. Entries in coverage.csv with earlier game captures describe the previous candidate.
- corrections.json maps each change to its files. corrections-sha256.json overrides the original candidate-sha256.json for changed files. The registry and this documentation are separate.
- The local review gallery lives in the Diablo workspace under plugin-dev/pd2rx-compendium/testing/runs/20261216-lightning-ui/corrections/index.html. The composites show exported artwork without native text or gameplay widgets.
- Run `py -3.12 -B pd2rx/docs/lightning-ui/verify_corrections.py` and `py -3.12 -B pd2rx/tools/check_customizations.py` from the worktree.

## Exit confirmation

The [exit helper](../../companions/exit-art/exit.cpp) compares the native modal prompt with the localized QuitGameConfirmation string. It shows the illustration only on the matching modal. Build it in a Visual Studio 2022 x64 developer shell using `pd2rx\companions\exit-art\build.cmd <SDK-include> pd2rx\companions`. The SDK must provide D2RLPlugin/resource.h. The optional candidate places the result in the mod-local plugins folder. An ordinary files-only installation keeps the native modal without the illustration.

## Appearance and state contracts

PROJECT uses seven independently traced shapes from the supplied lettering reference. Original glyph assets were unavailable. Main and pause retain the native 20 FPS animation and its attached flames. Controller variants inherit the main asset names. The separate underline is absent. Difficulty preserves difficulty messages and hit areas.

Skills use branch-specific full-panel layers with compensating offsets for the original tree content. Validate the controller layer at its actual size, including the negative image origin, rank wells, General Skills and focus. The XP, inventory ornament and waypoint edits preserve their native interaction layouts.

Options use dedicated local aliases derived from current native settings, video, sound, key binding, calibration and controller layouts plus the worktree GameplayOptionsPanel. These preserve message routing and frame indices. Apply, Default and Discard inherit the normal and pressed states. Hover is frame 3 and disabled is frame 2. Checked toggle frames remain 4 through 6. Settings tabs keep active frame 0 and inactive frame 1. The shared Chronicle and stash resources are unchanged. Duplicate keys in imported layouts were removed after comparing their effective parsed values.

## Optional Thin build

The [runtime manifest](../../lightning-ui/runtime/manifest.json) pins 167 inputs alongside the 3,126 Thin sprites. It includes the two bank layouts, the matching Compendium plugins and the tested Core UI and Pyre builds for Shared pages 1 through 15. Keep these together when using Thin. The standard companion installer remains unchanged.

Compiled DLLs are local build products. Supply the five plugins under `pd2rx/lightning-ui/runtime/d2rloader/plugins/` with the hashes listed above. The three unchanged plugins come from the original Thin snapshot. For Core UI and Pyre, apply the [Shared source patch](../../lightning-ui/shared-pages.patch) in a separate BRODIABLO/Diablo checkout at 682adefa9fc36c857367c5d2fab7b84e4c0f505c. In the Compendium tooltip-proof experiment, stage the Thin bank layout and use build_map_core.py and footer_search.py with the existing Core and Pyre pins. Build both targets in x64 Release. The verifier rejects mismatched plugin builds.

After generating the [Cosmetics prerequisites](pass6/README.md), run `python -B pd2rx/docs/lightning-ui/verify_corrections.py --candidate-output <new-file.json>` with Pillow installed. This writes 4,021 destinations using checkout-local files. The optional `--diablo` check additionally compares the art against the historical donor snapshot.
