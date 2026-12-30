# Compendium

`d2rl-ruffneckk-pd2rx-compendium.dll` draws the Compendium stash: the Uniques, Sets, Runewords, Maps and Materials
views and the Holy Grail counters. It is a prebuilt RuffnecKk plugin, installed like loot-filter through
`companions/manifest.json` `project_files`.

- Source: BRODIABLO/Diablo `plugin-dev/pd2rx-compendium/experiments/tooltip-proof` (its development home).
- Build: `plugin-dev/compatibility-check/experiments/pd2rx-shared-pages/build_candidate.py`, the owner-approved
  slot 3 candidate, rebuilt with the Holy Grail Progress label and approved on slot 5, then rebuilt (0.3.5) with the
  card search export `RXCompendiumSearchIndex` and the `compendium/Find` action that Stash Page Grid search uses.
- 0.3.6: hover tooltips on empty stash cells and on Maps and Bossing cells work on D2RLoader 1.4.2, and the plugin
  pins no D2RCore version or address (BRODIABLO/Diablo#1404). Only the Compendium is rebuilt, from its own
  `CMakeLists.txt` with `COMPENDIUM_NATIVE_HOVER=ON`, `core_common` set to this `plugin/common` and `stash_data` to
  `files/data`; `NATIVE-PREVIEW.md` in the source folder has the details.
- 0.3.7: on the Maps tab (BRODIABLO/Diablo#1709) a grid cell shows the native tooltip of that exact stored map, which
  core-ui names through `RXCoreMapHover` (`plugin/common/map_tab_view.h`); the map row shows only the map's name, set by
  core-ui; the 23 materials show theirs at their new cells. The first `RXCompendiumMapSlot` request after a clicked
  search result selects that map with `core-ui/StashMap_<code>`. Built as 0.3.6 was, on the current toolkit pin.
- 0.3.8: the Maps grid tooltip no longer needs the mouse pointer over the stash panel, so the pad's highlighted cell
  shows it wherever the pointer rests (BRODIABLO/Diablo#1710). Built as 0.3.7 was.
  SHA-256 `6e4990a55a8f2d1e8f2413f0661d9b0776b0333b8dba0beb283cc2f6eeb24f75`.
- 0.3.9: the Maps tab has the Corrupted Warlock's Ear as its 24th material, and the boss slot ids moved up one
  (BRODIABLO/Diablo#1712). It keeps 0.3.8's pad tooltip. Built as 0.3.7 was.
  SHA-256 `c982fed6c06f857be733d2d66d6116dd6c3fecad30b02f79b990fc8b86d850ae`.
- 0.3.10: with a controller, the cards of a collection take the D-pad's focus (BRODIABLO/Diablo#1614). They are
  `ButtonWidget`s in the controller layout only, so their tooltip lines are no longer reversed there. While a collection
  is open the stash tab's cells under it are hidden, and a card that goes away hands its focus to one still on screen
  (`pad_focus.h`). The mouse layout is not touched. Built as 0.3.7 was.
  SHA-256 `8ce4e2361aa6ea922cc29d7835f1c4b6c52d65d41702093b13cd381adadf146c`.
- 0.3.11: while core-events holds no Grail history for the character (the read failed), Uniques, Sets and Runewords
  say `Grail history unreadable` where the progress is, show no cards, and leave the card search index as it was
  (BRODIABLO/Diablo#1978). A history loaded later, at the next game, shows by itself. With a core-events without
  `Pd2rXReadLoadedDiscoveryHistory` the views work as in 0.3.10. Built as 0.3.7 was.
  SHA-256 `782b63e281e6d9b31e402f10077b47ded119abe4b16d0504bbc1d500ca7418af`.
- 0.3.12: a card's picture is drawn in a 408x392 box, because the cards are BC3 now and hold 6 transparent rows below
  their 386 (`pd2rx/tools/compress_sprites.py`). The concealed `???` frame stays raw, at 386. Built as 0.3.7 was.
  SHA-256 `0b65b131264a145ffecdf6388709d1dc2c46bbbbdafd57812a31ba4e1e7649a7`.
- Core counterpart: core-ui (stash pages, map slots), core-events (`maps/discovery.inc`, Grail discovery on drops)
  and core-rules (`discovery_socket.inc`, Grail discovery on socketing) carry the shared headers it expects.
- Art: `files/data/hd/global/ui/compendium/` and the stash layouts in `files/data/global/ui/layouts/`.

Replace the DLL only with a rebuild from that source, and update the hash above in the same PR.
