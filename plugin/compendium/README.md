# Compendium

`d2rl-ruffneckk-pd2rx-compendium.dll` draws the Compendium stash: the Uniques, Sets, Runewords, Maps and Materials
views and the Holy Grail counters. It is a prebuilt RuffnecKk plugin, installed like loot-filter through
`companions/manifest.json` `project_files`.

- Source: BRODIABLO/Diablo `plugin-dev/pd2rx-compendium/experiments/tooltip-proof` (its development home).
- Build: `plugin-dev/compatibility-check/experiments/pd2rx-shared-pages/build_candidate.py`, the owner-approved
  slot 3 candidate, rebuilt with the Holy Grail Progress label and approved on slot 5. SHA-256 `3b908d6a43e4c62a9c38e7ca7ba8d1e53ba1d794a3dffb408f87a0a1e65ee884`.
- Core counterpart: core-ui (stash pages, map slots), core-events (`maps/discovery.inc`, Grail discovery on drops)
  and core-rules (`discovery_socket.inc`, Grail discovery on socketing) carry the shared headers it expects.
- Art: `files/data/hd/global/ui/compendium/` and the stash layouts in `files/data/global/ui/layouts/`.

Replace the DLL only with a rebuild from that source, and update the hash above in the same PR.
