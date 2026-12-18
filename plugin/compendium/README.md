# Compendium

`d2rl-ruffneckk-pd2rx-compendium.dll` draws the Compendium stash: the Uniques, Sets, Runewords, Maps and Materials
views and the Holy Grail counters. It is a prebuilt RuffnecKk plugin, installed like loot-filter through
`companions/manifest.json` `project_files`.

- Source: BRODIABLO/Diablo `plugin-dev/pd2rx-compendium/experiments/tooltip-proof` (its development home).
- Build: `plugin-dev/compatibility-check/experiments/pd2rx-shared-pages/build_candidate.py`, the owner-approved
  slot 3 candidate. SHA-256 `de2788e27d6673d7a4337d6c75a48da37d019107345b1b1d199a4737401686d7`.
- Core counterpart: core-ui (stash pages, map slots), core-events (`maps/discovery.inc`, Grail discovery on drops)
  and core-rules (`discovery_socket.inc`, Grail discovery on socketing) carry the shared headers it expects.
- Art: `files/data/hd/global/ui/compendium/` and the stash layouts in `files/data/global/ui/layouts/`.

Replace the DLL only with a rebuild from that source, and update the hash above in the same PR.
