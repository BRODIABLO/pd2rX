# Dark Cathedral UI

Vincent's Dark Cathedral art handoffs restyle the Lightning UI (`../lightning-ui/`) in place. Each revision
was applied over the ones before it, in the order they arrived (BRODIABLO/Diablo#1313):

| Revision | Package | Native sprites | Scope |
| --- | --- | --- | --- |
| R6 | `pd2rX-Dark-Cathedral-R6-Codex.zip` | 398 | Full UI: panels, frames, slots, skill trees, cube and Transmute, main menu, character creation |
| R9 | `pd2rX-R9-Cathedral-Refinements.zip` | 62 | Cathedral HUD shell and joins, engraved HUD button row, crimson tab and button effects, skill-icon palette, R7 cube cleanup |
| R10 | `pd2rX-R10-Crimson-Glow.zip` | 38 | Bright crimson cores restored on the tab and button effects |
| R11 | `pd2rX-R11-Light-and-HUD-Fixes.zip` | 46 | Crimson reflected light on the button stone, full pointed HUD inset, pale iron run/walk button |
| R12 | `pd2rX-R12-All-Class-Skills.zip` | 48 | All eight classes' skill trees (desktop and controller) with R11 tab light, native arrows in neutral gray, all class skill-icon atlases |
| R13 | `pd2rX-R13-Menu-Review.zip` | 64 | Options and pause menu controls (buttons, short and large dropdowns, checkboxes, sliders, Calibrate, controller focus), close buttons including Character's `exit_red`, Sorceress Cold and Fire markings |
| R14 | `pd2rX-R14-Cathedral-UI-Fixes.zip` | 72 | Carousel and slider arrows, D2RLoader settings controls, pause/confirm/difficulty buttons, character-select toolbar, creation name field and question mark, selected-character frame, pause `Divider_Medium` |
| R15 | `pd2rX-R15-Crimson-Toolbar-Claude.zip` | 10 | Crimson lighting on the character-select toolbar: Create, Delete, Convert, portal (`Shop_Button`) and D2RLoader cog |
| R16 | `pd2rX-R16-Compendium-Cathedral-Claude.zip` | 56 | Compendium tabs and overlays, map tiers, set filters, storage cells, gray ornaments and Materials lines; 12 panel/footer files corrected here (see below) |
| R17 | `pd2rX-R17-R18-HUD-and-Menu-Buttons-Claude.zip` | 2 | Silver/crimson HUD level-up button (`panel/hud_02/quest_button`: Stats, Skills and Quest alerts) |
| R19 | `pd2rX-R19-Cathedral-Demon-Claude.zip` | 4 | Cathedral Devil: main-menu bottom-right ornament (`ProjectMenu/MainMenuR_R`) and confirmation illustration (`ProjectMenu/QuitDemon`) |
| R21 | `pd2rX-R21-NPC-and-Stat-Buttons-Claude.zip` | 8 + 3 layouts | NPC menus and scrolling speech framed with the Inventory border (new `panel/pd2rx/cathedral/npc_dialog_border`, new `scrollspeechpanelhd.json` mirroring the native layout); Character attribute buttons use the HUD level-up art with a dim disabled frame (`disabledFrame: 3`) and crimson controller focus |
| R21+crimson | this branch, `crimson_lines2.py` | 10 | Materials title, craft and navigation flourishes (also flanking the Uniques/Sets/Runewords tabs) and the vendor name separator recolored to the `Divider_Medium` crimson |
| R15+crimson | this branch, `crimson_buttons.py` | 10 | Character-select toolbar (Create, Delete, Convert, portal `Shop_Button`, D2RLoader cog): R15's pink rims and portal glow shifted to crimson (hue 355°, higher saturation, same luminance) |
| R15+cathedral | this branch, `cathedral_multiplayer.py` | 6 + 10 new | D2RLoader Multiplayer panel (sprites read from the running game's layout): Host/Browse tabs (`controller/panel/stash/v2/stashtabs`) take the Cathedral settings tabs; the selected Difficulty frame (`lobby/creategame/difficultyselector`, `creategame_difficultybtn_selected`), the Terrorized and Refresh buttons (`lobby/joingame/joingame_desecratedbtn`, `joingame_refreshbtn`) and the IP eye (`panel/party/eyebtn`) keep the game's face and icon with one clean crimson line; the vertical separator (`frontend/hd/final/frontend_divider`) the input slot caps (`panel/modals/inputslot`) , the text-box arrows (`lobby/creategame/creategame_textboxes`) and the beaded panel border and vertical line (`panel/tooltipborder/tooltipborder`) follow the `Divider_Medium` crimson. The loader's own `D2RLoader/Multiplayer/*` sprites (red-X type filter, rails) are not overridden |
| R23 | `pd2rX-R23-Transmute-and-Vendor-Buttons-Claude.zip` | 12 | Cube and Compendium Transmute, controller Transmute focus, vendor Repair, Repair All and Refresh in the level-up button style. R23's vendor-only close button and its layout redirect were declined; the vendor keeps the shared `panel/closebtn_4x`. R23 was built from pd2rX `main`'s buttons and replaces the R6 versions whole. There was no R22 package |
| R20 | `pd2rX-R20-Compendium-Frames-and-Controls-Claude.zip` | 26 + 2,976 cards | Unique/Set/Runeword card frames in cleaned gray metal (red paint removed), set plaque and filter frames, crimson hover on Show All/Missing/Owned, the progress button, bar hover and page arrows; crimson progress fill on a gray track |
| R18 | same archive | 4 | Frameless main-menu hover (`ProjectMenu/NavGold` frames 1 and 3) and a dedicated controller focus `ProjectMenu/NavCrimsonFocus` |

The Chronicle panel (`panel/chronicle/`, 46 files) was left gold by these packages. `pd2rx/tools/build_chronicle_cathedral.py`
recolours it afterwards; its hashes are not in `final-sha256.json`.

The open Horadric Cube and Sacrifice Altar panels have their own paintings (BRODIABLO/Diablo#2102): see
`pd2rx/art/cube-reliquary/` and `pd2rx/art/altar-sacrificial-slab/`.

The result covers 574 sprite paths under `files/data/hd/global/ui/`. 22 of them are new to pd2rX (registered in
`pd2rx/customizations/dark-cathedral-ui.toml`): R14 adds 14 native resource paths pd2rX did not override before and
4 pd2rX `numeric_*` arrows, R18 adds 2 controller focus sprites and R21 adds 2 NPC border sprites. Every other path
replaces an existing file. It adds no table. `final-sha256.json` lists each path's final hash and the revision that last wrote it.

R14 changes three layout fields:

- `_profilehd.json`: `SettingsNumericUpButtonFields` and `SettingsNumericDownButtonFields` use the new
  `panel/pd2rx/cathedral/r14/numeric_up` and `numeric_down` arrows instead of the shared scrollbar buttons, so the
  vertical scrollbar keeps its art.
- `characterdifficultymodalhd.json`: the difficulty `Prompt` heading is pale iron (202, 205, 204).

R18 changes one more layout: in `controller/mainmenubuttonribbonhd.json`, Settings, Cinematics, Credits and Exit use
`ProjectMenu/NavCrimsonFocus` as their focus indicator with offset x 0 (was the shared
`Controller/HoverImages/FrontEndButtonMed` at -2). The shared focus art is untouched.

R13's pause divider remap (`PauseMenu\Divider` at scale 0.494) is withdrawn: R14 ships `PauseMenu/Divider_Medium`
itself, so `pauselayouthd.json` is back to `main`.

## Provenance

- R6 was authored against `BRODIABLO/pd2rX` commit `431b9f4b1e8ed47d3fc66c66f608123492493a2f`. Every one of its 398
  source sprites was unchanged on `main` when this was applied.
- Each later package's accepted-baseline hashes matched the previous stage exactly, so no file was applied over drift.
- The register entries for these paths already existed (`lightning-ui`, `compendium-stash`, `lightning-mercenary`,
  `lightning-vendor-c`, `character-selection-ui`, `caleb-hud`). Their `contains = ["SpA1"]` checks still hold.

- R12 was built from the original pd2rX sprites (all 48 source blobs equal `main`). It replaces the R6 and R11
  Sorceress trees and icons, and drops the R4 hand-drawn Sorceress connectors in favor of the native arrows.
  Do not rerun the older `skill_tree_recolor.mjs` or connector recipes over it.
- R13's 40 files over earlier revisions matched their R6–R12 baselines. Its other 24 (controller hover images, short
  dropdown and dropdown-tile families, `settings/small` and `smallfocus`) were built from sprites identical to `main`.
- R14 left the other 458 earlier files byte-identical. 34 of its replacements were built from the branch's current
  file. 18 were rebuilt on purpose from a cleaner source, as its manifest declares: the pause arrows and
  `settings/check` from their pre-R13 art, and the loader cog, `Create`, `Shop_Button`, `frontend_convert`,
  `frontend_delete` and `roster_create_focus` from the original pd2rX sprites. The new carousel and creation
  resources come from the base game's own art (CascLib extraction), recolored.
- R16 was built from pd2rX `main` (`ff9f5ffd`). 18 of its sources were `main`'s gold art rather than the R6 files
  on this branch, and its baked panel/footer trim (`backing`, `storage`, `personal-shared`, `maps`,
  `footer-storage`, `footer-backing`, HD and lowend) replaced the inventory-style iron frame with a thin gray one.
  Vincent rejected that frame. `r16_frame_fix.py` rebuilds those 12 files: R6's frame band (34 px HD, 18 px lowend,
  the same frame as `panel/pd2r/inventory_background`), R16's interior, and the footer line replaced by the crimson
  `PauseMenu/Divider_Medium` (R14) scaled to 1520 × 16 (760 × 8 lowend). Native headers and alpha are unchanged.
  `final-sha256.json` marks them `R16+frame`.
- Vincent then asked for `ornaments` and `materials/separators` (HD and lowend) in crimson instead of R16's gray.
  `crimson_lines.py` maps each gray pixel, by brightness rank, onto the color ramp of `PauseMenu/Divider_Medium`;
  shapes, alpha and headers are unchanged. They are marked `R16+crimson`. A second pass,
  `crimson_lines2.py`, did the same for `materials/titles`, `craft`, `navigation` and the vendor separator under the NPC name
  (marked `R21+crimson` where R21 wrote last). R16's installer and its `thin.py` generator hook were not applied.
- R20's 26 small files were built from this branch's exact R6/R16 versions. Its card recipe
  (`recipe/apply_card_frames.cjs`, run through `integration/cathedral_r20.py` against this checkout only) patched
  all 2,976 baked cards under `compendium/` in place: only pixels matching its per-position frame palette change,
  174,406 unrecognized pixels were kept. `r20-cards-sha256.json` lists the resulting card hashes. Those are the raw cards: since then every card is stored as BC3 (`SpA1` version 61) by `pd2rx/tools/compress_sprites.py`, so the shipped hashes differ. To change card art, start from the raw cards in the Git history at 7dc8bf887 and compress the result once. It also set
  `ProgressTrack` to `[0.18, 0.18, 0.18, 1]` and `ProgressFill` to `[0.68, 0.06, 0.09, 1]` in the desktop and
  controller `bankexpansionlayouthd.json`. R20 does not touch the 12 frame files rebuilt above or the crimson lines.
  Not applied here: R20's installer edits to the Diablo repo's Compendium source (`thin.py` hook and the
  `Discovery Progress` → `Holy Grail Progress` rename in `catalogue_presentation.h`); the rename landed later through
  a DLL rebuild (see "Holy Grail label and HUD Help").
- `r16_frame_fix.py`, `crimson_lines.py` and `crimson_lines2.py` are provenance records of how those files were made.
  They read the pre-fix art, so do not rerun them over this tree.
- R15's 10 baselines matched the R14 files exactly. The dedicated disabled cells of Delete, Convert and the cog stay
  byte-identical to R14.

## Known limits

- The pinned Warlock controller lowend source, page 1, lacks a short diagonal arrow segment that the HD source has.
  R12 keeps the source as it is.
- The HUD's run/walk routing is inherited from the game. The art keeps the native frame order; the in-game check
  confirms the binding.
- `CarouselWidget` names no arrow art in the layouts; R14's choice of `FrontEnd_BracketLeft`/`Right` comes from the
  base game's resources and needs the in-game check to confirm.
- D2RLoader builds its settings screens from a packed resource at runtime, so R14 could not see every binding there.
- The in-game HUD Help button (`helpbuttonpanelhd.json`, widget `Help`) is inherited from the base game and not in
  the repository, so R17 could not confirm which sprite it uses. If it binds `PANEL/HUD_02/quest_button` it already
  has the R17 art; otherwise it still needs its own pair.
- R17 has no controller level-up replacement: that source has only two frames.
- R13 records two older close-button aliases whose current routing it could not verify; they keep their earlier art.

## Holy Grail label and HUD Help

- The Compendium DLL (`plugin/compendium/`) was rebuilt with R20's two-literal rename in `catalogue_presentation.h` (Discovery Progress to Holy Grail Progress). An unpatched rebuild from the same inputs reproduced the shipped `de2788e2…` byte for byte first. Inputs: Diablo working-tree Compendium source, catalogue pd2rX `a100c5f`, toolkit `fc2a446`, the `ui-r6` core and bank data, the qualified native preview header, native hover on, `/Brepro`. New SHA-256 `3b908d6a43e4c62a9c38e7ca7ba8d1e53ba1d794a3dffb408f87a0a1e65ee884`.
- The in-game HUD Help button (stock `helpbuttonpanelhd.json`, widget `Help`) uses `PANEL/HUD_02/quest_button`, which R17 already restyles. No further art is needed.

## In-game approval

Vincent approved the full branch in game on 2026-12-20 (slot 5): R6 to R23 without the R23 vendor close, the stat-button hide, the Holy Grail Progress label, and the inventory's Cosmetics tabs drawn in the new frame.
