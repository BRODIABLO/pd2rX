# In-game item database (BRODIABLO/Diablo#864)

A private local companion: Falendar's D2RR Item Database plugin (`d2rl-item-database.dll`, MIT) built with catalogs
written from pd2rX's own tables. It is not in `companions/manifest.json`, not in any pd2rX release, and no DLL is
committed; players installing pd2rX do not get it. Whoever wants it builds the DLL locally (below) and installs it
themselves. Open it in game with Alt+S or the `itemdb` console command. It lists uniques, sets, runewords, bases and Cube recipes.
The plugin's Item Enchants and Orbs tabs stay empty: PD2R has no such recipes.

## License check (source at `cc3818f`)

- `LICENSE` at the pinned commit is MIT, Copyright (c) 2026 Falendar: use, copy, modify, distribute and sell are allowed
  when the notice stays. The notice is in `NOTICE.md`.
- The plugin's *data* is not MIT. Falendar's PERMISSIONS document in his repository says its Reimagined website and wiki catalogs rest on
  Collin's plugin-specific permission only. pd2rX uses none of them: `item_database.py` writes both catalogs from
  `files/data/`, and a test fails if the word "Reimagined" reaches the output.
- Falendar's AI disclosure (his AI_DISCLOSURE file) needs no action.
- Result: the source may be redistributed as a built DLL and adapted. The DLL stays private, so nothing is redistributed.

## Tools

```
python pd2rx/tools/item_database.py OUT            # database.json, guides.json, generation-report.json
python pd2rx/tools/item_database.py OUT --check    # fail when OUT differs from the tables
python pd2rx/tools/build_item_database.py WORK     # fetch the pinned sources, embed the catalogs, build the DLL
```

## Build and install it yourself

```
python pd2rx/tools/build_item_database.py C:/path/to/new-work-dir
```

`WORK` must not exist yet or must be empty. The tool prints the DLL path and its SHA-256. Copy
`d2rl-item-database.dll` into `<mod>/d2rloader/plugins/` of the pd2rX install. Rebuild and copy again whenever
the item or Cube tables change. The build needs git, Python 3.11+, CMake and the Visual Studio 2022 Build Tools.

The DLL embeds its catalogs as resources and reads no file from the mod folder, so the catalogs cannot be shipped as
loose JSON. Rebuild the DLL after table changes that touch items or Cube recipes. `build_item_database.py` fetches the
plugin and the SDK by commit (git verifies both), checks the nlohmann/json header's SHA-256, replaces the Reimagined
branding (overlay title, plugin name, description; each edit asserts its match count) and builds with the Visual Studio
2022 Build Tools.

Properties the tables express only through operands (on-hit skills, aura levels, damage over time) print as
`code (tooltip) [parameter, roll]` rather than a guessed sentence; the generator counts them in
`generation-report.json`.

## Wiki cross-check

Compared with wiki.projectdiablo2.com's "All Unique Weapons", "All Unique Non-Weapons", "All Set Items" and "All
Runewords" pages (fetched 2026-12-11), by item name and required level:

| Page | Wiki items | Found by name | Level differs |
|---|---|---|---|
| Unique weapons | 233 | 231 | 5 |
| Unique non-weapons | 207 | 201 | 1 |
| Set items | 128 | 127 | 1 |
| Runewords | 105 | 105 | not compared |

The wiki follows PD2's current season, pd2rX follows PD2R's tables, so the leftovers are data differences, not
generator faults: names the wiki lists and the tables do not carry (Embersworn, Armageddon's Blade, Spirit Shroud,
Kadala's Heirloom, the Rainbow Facets), and levels PD2R set otherwise (Atma's Wail 51 against the wiki's 41, Heaven's
Light 61 against 72). pd2rX has 12 more runewords than the wiki page (Hysteria, Mania, Mosaic, Metamorphosis, Ground,
Temper, Hearth, Cure, Bulwark, Coven, Vigilance, Ritual).

## Not published

The DLL is deliberately private (maintainer decision, 2026-12-12): no `companions/manifest.json` entry, no release asset
anywhere, no committed binary. Publishing it later is a separate decision.
