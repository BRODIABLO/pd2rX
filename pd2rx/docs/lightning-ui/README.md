# Lightning UI

The Lightning UI ships as final art in `files/data`: the Engraved Bronze frames and the Compendium stash the owner
approved on slot 3 (2026-12-17). There is no build-time frame pass and no optional Thin build any more. The
Compendium stash also needs [its plugin](../../../plugin/compendium/README.md) and the core-ui, core-events and
core-rules stash and Grail code in `plugin/`. To change a screen, replace its sprite in `files/data` and its
`pd2rx/customizations/` entry in the same PR.

[Pass 6](pass6/README.md), the [acceptance ledger](pass6/ACCEPTANCE.csv) and [31 screen families](pass6/UI-COVERAGE.csv)
record how the art was made. [Pass 3](pass3/README.md) and [Pass 2](pass2/README.md) are older history.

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

## Historical first correction pass

The original checkout was missing. Its existing branch codex/lightning-ui was checked out again at 946137f9. All 399 frozen files from the last UI-only test candidate were verified against their original hashes before restoration. Unrecorded local work cannot be reconstructed from those hashes. The cathedral experiments are separate and excluded. The accepted stash footer is preserved.

## Review

- ACCEPTANCE.csv tracks C01 through C10. The current results are offline only. Entries in coverage.csv with earlier game captures describe the previous candidate.
- corrections.json maps each change to its files. corrections-sha256.json overrides the original candidate-sha256.json for changed files. The registry and this documentation are separate.
- The local review gallery lives in the Diablo workspace under plugin-dev/pd2rx-compendium/testing/runs/20261216-lightning-ui/corrections/index.html. The composites show exported artwork without native text or gameplay widgets.

## Exit confirmation

Like ReMoDDeD, the confirmation layout shows the demon (`ProjectMenu/QuitDemon`) on every confirmation, with the prompt above it. It needs no plugin; the Exit Art plugin is retired and older receipts still list it.

## Appearance and state contracts

PROJECT uses seven independently traced shapes from the supplied lettering reference. Original glyph assets were unavailable. Main and pause retain the native 20 FPS animation and its attached flames. Controller variants inherit the main asset names. The separate underline is absent. Difficulty preserves difficulty messages and hit areas.

Skills use branch-specific full-panel layers with compensating offsets for the original tree content. Validate the controller layer at its actual size, including the negative image origin, rank wells, General Skills and focus. The XP, inventory ornament and waypoint edits preserve their native interaction layouts.

Options use dedicated local aliases derived from current native settings, video, sound, key binding, calibration and controller layouts plus the worktree GameplayOptionsPanel. These preserve message routing and frame indices. Apply, Default and Discard inherit the normal and pressed states. Hover is frame 3 and disabled is frame 2. Checked toggle frames remain 4 through 6. Settings tabs keep active frame 0 and inactive frame 1. The shared Chronicle and stash resources are unchanged. Duplicate keys in imported layouts were removed after comparing their effective parsed values.
