# Compendium

`d2rl-ruffneckk-pd2rx-compendium.dll` draws the Compendium stash: the Uniques, Sets, Runewords, Maps and Materials
views and the Holy Grail counters. It is a prebuilt RuffnecKk plugin, installed like loot-filter through
`companions/manifest.json` `project_files`.

- Source: BRODIABLO/Diablo `plugin-dev/pd2rx-compendium/experiments/tooltip-proof` (its development home).
- Build: `plugin-dev/compatibility-check/experiments/pd2rx-shared-pages/build_candidate.py`, the owner-approved
  slot 3 candidate, rebuilt with the Holy Grail Progress label and approved on slot 5, then rebuilt (0.3.5) with the
  card search export `RXCompendiumSearchIndex` and the `compendium/Find` action that Stash Page Grid search uses.
  SHA-256 `d4072a45c866decc58d4642ab6cf4ca008bb0166f5e381a02fc337a100848eb8`.
- Core counterpart: core-ui (stash pages, map slots), core-events (`maps/discovery.inc`, Grail discovery on drops)
  and core-rules (`discovery_socket.inc`, Grail discovery on socketing) carry the shared headers it expects.
- Art: `files/data/hd/global/ui/compendium/` and the stash layouts in `files/data/global/ui/layouts/`.

Replace the DLL only with a rebuild from that source, and update the hash above in the same PR.
