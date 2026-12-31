# Stash Page Grid (pd2rX build)

`stash-page-grid.dll` is Unique OC's Stash Page Grid with pd2rX's changes. It replaces Pyre Stash Search. It ships
with Unique OC's permission (granted to the pd2rX owner on 2026-12-18) and carries code from Pyre Stash Search under
PyreFly's permission ([licenses/PyreFly-LICENSE.txt](licenses/PyreFly-LICENSE.txt)). It is installed through
`companions/manifest.json` `project_files`; pd2rX's settings are `companions/config/stash-page-grid.toml`.

- What it does: a page grid beside the stash (darkred-ultra skin) with right-click page notes and colors, and Search,
  which sits in the Compendium footer box whenever that box is shown. Search takes Pyre Stash Search's syntax: stat
  text, `&`, `|`, `-`/`!`, quality, socket and stat shorthands, and `dupe`. Ctrl+wheel pages Shared; Ctrl+Shift+wheel
  cycles the stash tabs.
- Compendium links: with the Compendium loaded, Search also lists every Uniques, Sets and Runewords card (the 8
  secret entries only once found or owned) and the Materials, Gems/Runes and Maps items held. Clicking a card opens
  its Compendium tab and page with the filters reset and pulses it; clicking a held item opens its tab, and a map
  its tier. Without the Compendium, Search is unchanged.
- Deposit Materials: a button in the inventory panel, left of the gold (keyboard and mouse only), and the Shift+D key
  (rebindable in Controls, under Stash Page Grid) move gems, runes and materials to their stash tabs, from the inventory
  and from a Horadric Cube in it. Through core-ui's `Pd2rXDepositMapItems` they also move maps, map materials and boss items to
  their Maps and Bossing cells. Maps in the Cube stay, the four boss entry items included. The carried gold goes to the personal stash, then to the shared tabs. `deposit_enabled = false` turns the button and the key off.
- Shared pages: the grid, jumps, paging and search use only public Shared pages, skipping the reserved Maps and
  Bossing pages ([plugin/common/shared_pages.h](../common/shared_pages.h), copied into the source).
- Names and colors: they are kept for every public Shared page, 1 to 993 (BRODIABLO/Diablo#2035).
- Scroll bar: the page grid's bar is crimson at every resolution, brighter on hover and while dragging
  (BRODIABLO/Diablo#1926).
- Page numbers: above 1440p they follow the cell height, 36 px at 3840x2160 instead of 24; up to 1440p their
  size is unchanged (BRODIABLO/Diablo#1957).
- Low graphics memory: when a D3D12 creation fails, the grid art stays off until the next start, the plugin log names the
  step and the `hr` once, and the stash keeps D2R's own look (BRODIABLO/Diablo#1607).
- Renderer: the grid draws through D2RLoader's GraphicsService after the game's UI, below other plugins' windows, with
  no Direct3D or DXGI hook of its own. It needs D2RLoader 1.4.2 (BRODIABLO/Diablo#1926).
- Source: jaycachou-svg/stash-page-grid `6b0178c105acec67114e466ccf38336acd1e2e14` (0.5.39), with the changes listed
  in BRODIABLO/Diablo `plugin-dev/stash-page-grid/CHANGES.md`. Build: `py -3 plugin-dev/stash-page-grid/build.py
  <session>` (Visual Studio 2022 x64, PluginSDK 0.6.0 `9345b95`, Dear ImGui 1.91.5), 3,666,432 bytes,
  from BRODIABLO/Diablo commit `d44eaf961e40fee1083006a1dabf074d9a270af4`.
  SHA-256 `7db20327c131e1093a1ee3e52845d6af60fb03c67ad831ad51f18d15141e4a14`.

Replace the DLL only with a rebuild from that source, and update the hash above and in `tools/tests/test_no_game_files.py`
in the same PR.
