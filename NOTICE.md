# Notice

PD2 Resurrected is a free, non-commercial fan project.

## What the MIT license covers

[`LICENSE`](LICENSE) (MIT) covers only our own original work in this repository: the plugin code (`plugin/`), tools and
scripts (`tools/`, `tests/`), documentation, and our own changes to game data as far as they are ours to license.

It does **not** cover, and grants no rights to:

- **Diablo II and Diablo II: Resurrected** game assets and data (Blizzard Entertainment). `files/data/` holds data derived
  from the game, modified for this mod; it remains Blizzard's and, where recreated from Project Diablo 2, the PD2 team's.
- **Project Diablo 2**: its content, design and data, which this project recreates or builds on. This includes the upscaled PD2 item pictures in `merge/art/`. All credit for them goes to
  the Project Diablo 2 team and its contributors.
- **The bundled companion plugins** below. Each retains its own license. The manifest lists downloaded
  builds and project files separately.
- **Ruff Loot Filter** (`loot-filter.dll`, source in [plugin/ruff-loot-filter](plugin/ruff-loot-filter/)) is pd2rX's own
  loot filter, built from PyreFly's Pyre Loot Filter ([Pyre-Flies/D2R-Mods](https://github.com/Pyre-Flies/D2R-Mods)). pd2rX
  changes and distributes that code with PyreFly's permission, given to Vincent (RuffDood) on 2026-12-18. PyreFly keeps all
  rights: this permission does not relicense it under MIT. Its [license](plugin/ruff-loot-filter/LICENSE) ships as
  `licenses/ruff-loot-filter/LICENSE`.
- **The sixteen drop sounds** (`Filter01.flac` through `Filter16.flac` in `files/data/hd/global/sfx/item/`)
  are the sounds shipped with PD2 Resurrected 0.8.1-alpha. The project distributes them by permission
  as separate assets. The former plugin archive carried the files and does not establish their ownership.
- **Hero voice and weapon hit sounds** (the FLACs `pd2rx/customizations/enhanced-sounds-hero-weapon.toml` names under
  `files/data/hd/global/sfx/combat/`) come from Enhanced Effects, in BKVince, RuffDood's own mod. pd2rX ships them with
  their permission. The MIT license does not cover them.
- **Skill sounds** (the FLACs `pd2rx/customizations/enhanced-sounds-skills.toml` names under `files/data/hd/global/sfx/`):
  these skill sounds come from Enhanced Effects, in BKVince, RuffDood's own mod. pd2rX ships them with their permission.
  The MIT license does not cover them.
- **Monster, bow, crossbow and Necromancer sounds** (the FLACs `pd2rx/customizations/enhanced-sounds-monsters.toml`
  names under `files/data/hd/global/sfx/`) are from **The Sounds of Variation by WyRuZzaH**, taken from BKVince, RuffDood's
  own mod. pd2rX ships them with permission. The MIT license does not cover them.
- **Cave, crypt, harem, lava, mesa and sewer ambience and the Act 5 town track** (the FLACs
  `pd2rx/customizations/enhanced-sounds-ambience.toml` names under `files/data/hd/global/`) are taken from BKVince (the ambiences are D2Pack's),
  RuffDood's own mod. pd2rX ships them with permission. The MIT license does not cover them.
- **Skill, hit and menu sounds and the Colossal Ancients' Madawc's storm** (the FLACs `pd2rx/customizations/enhanced-sounds-effects.toml`
  names under `files/data/hd/global/sfx/`) are D2Pack's sounds, taken from BKVince,
  RuffDood's own mod. pd2rX ships them with permission. The MIT license does not cover them.
- **SQLite** 3.54.1, which is [in the public domain](https://sqlite.org/copyright.html), is statically linked into core-rules.
- **Monocypher** 4.0.2 by Loup Vaillant and contributors, used under its [CC0 option](https://monocypher.org/), is statically linked
  into core-rules to check signed player presentations.
- **StormLib** by Ladislav Zezula is statically linked into core-rules, core-events, core-ui and d2rl-buffhud. Its MIT notice is below.
- **D2RLoader** and its PluginSDK (MIT, D2RLoader contributors), which plugins here are built with.
- **MXL2012-D2R** tools ([Nugwa628/mxl2012-d2r](https://github.com/Nugwa628/mxl2012-d2r), MIT, Copyright (c) 2026
  mxl2012-d2r contributors): `tools/pd2_25d_stage.py` runs them and reads `model_lod_desc.bin` by the layout of
  MXL2012-D2R `tools/model_lod_desc.py`. No Median XL content is used. `tools/pd2_25d_upscale.py` runs their `maps_upscale.py`. `tools/pd2_art_mxl.py` holds four of its functions
  (`maps_upscale.py` @ af17598), with their MIT notice.
- **Rack Randomizer** ([MadMike616/d2rl-rack-randomizer](https://github.com/MadMike616/d2rl-rack-randomizer), MIT,
  Copyright (c) 2026 MadMike): `plugin/core-rules/skill/rack_randomizer.cpp` is ported from it (v1.0.0, with D2RLoader
  1.4.x native checks) and keeps its MIT notice in the file header. That file is MadMike's work under his license, not
  ours.
- **Weapon Swap Queue** ([CelestialRayOne/d2rloader_plugins](https://github.com/CelestialRayOne/d2rloader_plugins), MIT, Copyright
  (c) 2026 Bogdan Bulai): `plugin/common/weapon_swap_queue.h` and `plugin/core-ui/weapon_swap_queue_parts/weapon_swap_queue.cpp`
  are ported from its `plugins/weapon-swap-queue` (v1.1.0 at commit `924072545985e0d1bef58c3362c1c1572531aa2e`) and keep its
  MIT notice in the header. That code is CelestialRayOne's work under his license, not ours.
- **Whirlwind Follow Cursor** ([CelestialRayOne/d2rloader_plugins](https://github.com/CelestialRayOne/d2rloader_plugins), MIT,
  Copyright (c) 2026 Bogdan Bulai): `plugin/core-rules/skill/whirlwind_follow.h` and `whirlwind_follow.cpp` are ported from the
  `cyclone` part of its `plugins/whirlwind-follow-cursor` (commit `924072545985e0d1bef58c3362c1c1572531aa2e`), changed for pd2rX,
  and keep its MIT notice in the header.
- **A Darker Atmosphere** ([latedozer/Horror-mod](https://github.com/latedozer/Horror-mod), MIT, Copyright (c) 2026 Latedozer),
  version 1.6.1 at commit `561dedc06be9db245239646550aa9fc9d9a81454`, with **Heart of Darkness** from Castalia
  ([grant0711/d2r-castalia](https://github.com/grant0711/d2r-castalia), MIT, Copyright (c) 2026 Grant (grant0711) and Castalia
  Contributors) at commit `696b86fde69bb35f2e3595732677d29dfb6f8919`: each zone's darkness, storm strength and sound level.
  `plugin/horror-night/` and `pd2rx/tools/horror-night/` hold both, changed for pd2rX. Their MIT notices are in
  [`plugin/horror-night/LICENSE`](plugin/horror-night/LICENSE).
- **D2RR Item Database** ([falendar85/d2rr-item-database](https://github.com/falendar85/d2rr-item-database), MIT, Copyright (c) 2026
  Falendar), the in-game item database: `pd2rx/tools/build_item_database.py` builds it from the source at commit
  `cc3818f8fb7d3126effd91413891d0cbc0473223` (v0.5.3 plus its merge) with its Reimagined branding replaced. Its MIT notice:
  "Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
  documentation files (the \"Software\"), to deal in the Software without restriction ... The above copyright notice and this
  permission notice shall be included in all copies or substantial portions of the Software." The upstream catalogs
  (from the D2R Reimagined website and wiki, with plugin-specific permission only) are **not** used: pd2rX's
  catalogs come from its own tables. The build also uses the D2RLoader PluginSDK (MIT) and nlohmann/json 3.12.0 (MIT).
- **Project Diablo 2 Wiki** ([wiki.projectdiablo2.com](https://wiki.projectdiablo2.com/wiki/Main_Page), text by its contributors,
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)): the `pages/` folder of the private `BRODIABLO/pd2rX-wiki`
  repository holds the imported wiki text, and `pd2rx/tools/build_wiki.py` builds the pd2rX wiki website from it. That folder, the
  website text adapted from it and the wiki sentences quoted in `pd2rx/wiki/corrections/` are under CC BY-SA 4.0, not pd2rX's
  license. Every website page made from a wiki page links to it, names its revision and states the license. No image of the wiki
  is used, and the samples in `pd2rx/tests/fixtures/wiki/` are our own text.
- **Skorbis Ingame Wiki** 0.2.1 ([Skorbis/d2rl-skorbis-suite](https://github.com/Skorbis/d2rl-skorbis-suite), MIT, Copyright (c)
  2026 Skorbis) at commit `22b647f37f9b68de3f3bc6e4adfa9fd831064fde`: `pd2rx/tools/wiki/game/`, which writes pd2rX's in-game wiki
  pages, adapts its panel approach, its pause menu button and its text width numbers. None of its files is included. Its MIT
  notice is [below](#skorbis-ingame-wiki). By its own
  [credits](https://github.com/Skorbis/d2rl-skorbis-suite/blob/22b647f37f9b68de3f3bc6e4adfa9fd831064fde/CREDITS.md), that wiki includes work by
  **Finkster** ([Runewords Info UI Panel for D2RMM](https://www.nexusmods.com/diablo2resurrected/mods/417) 2.3: the runeword list
  and its affix text) and **jeffjks** ([Item Dictionary for D2RMM](https://www.nexusmods.com/diablo2resurrected/mods/582) 2.12:
  the item base layout, item frames and item pictures). Skorbis's MIT license does not cover their work. pd2rX includes no code,
  data or picture of either.
- **Real-ESRGAN** ncnn-vulkan v0.2.5.0 (MIT, Xintao Wang; models BSD-3-Clause; ncnn BSD-3-Clause, Tencent): run
  locally by `tools/pd2_25d_upscale.py`. The tool itself is not bundled. Generated map textures and Cosmetics sprites remain derivative game art.
- **OpenAI image generation** (the image tool built into Codex, ImageGen): the remastered map tiles in the release's 2.5D
  textures are repaints made with it from the game's own tiles ([`docs/process/art-generation.md`](docs/process/art-generation.md)).
  They are derived from Blizzard and PD2 art, so the MIT license does not cover them. pd2rX's releases take the finished map
  models, textures and moving liquids from PD2 Resurrected's 0.11.0 release, by synpoox and its contributors. The unique item icons in
  [`merge/art/unique-icons/`](merge/art/unique-icons/README.md) (contributed by RuffDood) are also made with it, from Blizzard's art,
  and the MIT license does not cover them either.

| Companion | Source | Author | License |
|---|---|---|---|
| Stash Page Grid | [jaycachou-svg/stash-page-grid](https://github.com/jaycachou-svg/stash-page-grid) 0.5.39, pd2rX build in [plugin/stash-page-grid](plugin/stash-page-grid/README.md) with Unique OC's permission; its search carries Pyre Stash Search code with PyreFly's permission | Unique OC, PyreFly | No license: redistributed with the authors' permission. [PyreFly's license](plugin/stash-page-grid/licenses/PyreFly-LICENSE.txt), [third-party notices](plugin/stash-page-grid/licenses/THIRD-PARTY-NOTICES.md) |
| D2R Ragdoll Physics Mod 1.1.0 | [Nexus Mods 1402](https://www.nexusmods.com/diablo2resurrected/mods/1402), unmodified, in [pd2rx/companions/d2r-ragdoll](pd2rx/companions/d2r-ragdoll/README.md) with 4Spartah's permission | 4Spartah | [4Spartah's license](pd2rx/companions/d2r-ragdoll/README.txt) (proprietary; redistributed by permission) |
| Auto Pickup | RuffnecKk build of [atsay714/D2R-Pickit](https://github.com/atsay714/D2R-Pickit) 0.10.1, pd2rX build in [plugin/auto-pickup](plugin/auto-pickup/README.md) | Andrew Tsay (atsay714), RuffnecKk | MIT, with [third-party notices](plugin/auto-pickup/THIRD_PARTY_NOTICES.md) |
| Buff HUD | [Pyre-Flies/d2rl-buff-hud](https://github.com/Pyre-Flies/d2rl-buff-hud) | PyreFly | [MIT](https://github.com/Pyre-Flies/d2rl-buff-hud/blob/main/LICENSE) |
| Ethereal Item Rules | [RuffDood/RuffnecKk-D2RLoader-Suite](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite) | RuffnecKk | MIT |
| Cast Triggers | 1.3.1 build in [RuffDood/RuffnecKk-D2RLoader-Suite 36726176](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/367261766ea34506b088e75440e533472b819d57/pd2rx/cast-triggers): [Project-Resurrected/d2r-tools 034bbab4](https://github.com/Project-Resurrected/d2r-tools/tree/034bbab4/plugins/cast-triggers) plus a hooked-GetServerUnit check, D2RLoader 1.4.2 support and item casts that keep their item-effect function | RuffnecKk and contributors | MIT, with separate third-party notices |
| Floating Damage | 2.0.0+v142.1 build in [RuffDood/RuffnecKk-D2RLoader-Suite b30cbad9](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/b30cbad940782821a1e00ce04866145a21b4a0ff/pd2rx/floating-damage); adapts [locbones/D2RHUD-2.4](https://github.com/locbones/D2RHUD-2.4), design from [Fr4nsson/D2RDamageNumbers](https://github.com/Fr4nsson/D2RDamageNumbers) | RuffnecKk and contributors | MIT, with [third-party notices](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/blob/b30cbad940782821a1e00ce04866145a21b4a0ff/THIRD_PARTY_NOTICES.md) |
| Death Recap | [Project-Resurrected/d2r-tools e56e0eeb](https://github.com/Project-Resurrected/d2r-tools/tree/e56e0eeb22c1ee953c36fa1439aaa0f6208781ac/plugins/death-recap), pd2rX build for D2RLoader 1.4.2 from [BRODIABLO/Diablo plugin-dev/death-recap](https://github.com/BRODIABLO/Diablo/tree/main/plugin-dev/death-recap) | Synpoo | MIT, including [StormLib notice](plugin/death-recap/THIRD_PARTY_NOTICES.md) |
| DPS Counter | [Project-Resurrected/d2r-tools](https://github.com/Project-Resurrected/d2r-tools) | synpoox | MIT (our own plugin) |
| Bind and Summon, built into core-rules | pd2rX's own code; the kept-pets file, the settings keys and the engine notes come from [Project-Resurrected/d2r-tools](https://github.com/Project-Resurrected/d2r-tools/tree/main/plugins/bind-and-summon) | synpoox (idea: yinyin333333's plugin) | MIT |
| Left Click Auras | [Project-Resurrected/d2r-tools](https://github.com/Project-Resurrected/d2r-tools/tree/3184b935d9946dcde2a0cb51d9ddc2cdcf7b5acf/plugins/left-click-auras) 0.1.1, pd2rX build for D2RLoader 1.4.2 in [pd2rx/companions/left-click-auras](pd2rx/companions/left-click-auras/README.md) | Synpoo (clean-room of CelestialRayOne's plugin) | [MIT](pd2rx/companions/left-click-auras/LICENSE), with its [notice](pd2rx/companions/left-click-auras/NOTICE.txt) |
| Potion Counter | [Project-Resurrected/d2r-tools](https://github.com/Project-Resurrected/d2r-tools) | synpoox | MIT (our own plugin) |

## Rune downgrade recipes

The Horadric Cube's rune downgrades follow the "RUNE DOWNGRADING" recipes of PD2 Single Player Plus
([Lukaszpg/PD2-Single-Player-Plus-mod](https://github.com/Lukaszpg/PD2-Single-Player-Plus-mod), MIT, Copyright (c) 2023
Łukasz), commit `c097dbcbd5bfeaa8a1eecdc4472ba40a16a7fcb7`, rewritten for pd2rX's rune codes. Only the recipes are taken.
MIT permission: the above copyright notice and the [license text](https://github.com/Lukaszpg/PD2-Single-Player-Plus-mod/blob/c097dbcbd5bfeaa8a1eecdc4472ba40a16a7fcb7/LICENSE)
apply to copies or substantial portions.

## No affiliation

We are not affiliated with, endorsed or sponsored by the Project Diablo 2 team, Blizzard Entertainment, or the authors of
the bundled companion plugins. All credit for their work goes to their original creators.

## Trademarks

Diablo, Diablo II, Diablo II: Resurrected, Blizzard, Battle.net and Project Diablo 2 are trademarks or names of their
respective owners, used here only to say what this mod is for.

## Use

- You need your own legitimately owned copy of Diablo II: Resurrected. This project ships no Blizzard game files beyond the
  modified data described above.
- For offline / single-player use only. Do not use it on Battle.net: it can get your account actioned.
- Use at your own risk, with no warranty. Mods and plugins can crash the game and lose or corrupt characters and saves;
  back up yours.
- Free and non-commercial: do not sell it.

## Takedown

Rights holders: open a [GitHub issue](https://github.com/Project-Resurrected/pd2-resurrected/issues) and we will promptly remove the
content in question.

## StormLib license

The MIT License (MIT)

Copyright (c) 1999-2013 Ladislav Zezula

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.

## Companion notices

The same pinned companion builds and their existing terms apply in loose and packed installs.
A change of packaging grants no permission to redistribute these files on another site.

### PyreFly plugins (Pyre Loot Filter, and the Pyre Stash Search code in Stash Page Grid)

Copyright (c) 2026 PyreFly

All rights reserved.

No permission is granted to use, copy, modify, merge, publish, distribute,
sublicense, or sell this software unless the copyright holder grants that
permission in writing. Third-party components remain subject to their own
licenses, including the D2RLoader Plugin SDK referenced as a Git submodule.

### Ethereal Item Rules

MIT License

Copyright (c) 2026 RuffnecKk and contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

### D2R Tools

MIT License

Copyright (c) 2026 Synpoo

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

### Skorbis Ingame Wiki

This notice also covers the Skorbis QoL Bundle (same repository and commit), where pd2rX's protection after a loading screen comes from.

MIT License

Copyright (c) 2026 Skorbis

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Item notes: boss gear tags and brick bases

The stat limits of the "Good for:" boss notes on rare and crafted gear come from the Boss Gear Tags Display section of
Erazure's loot filter (FiltersBy-Erazure/PD2-Loot-Filter, commit dd84bfbde06d9bf552e36c55a8881de49f34183b), used with
Erazure's permission. The weapon bases per class and the item and affix level limits of the "Good base to corrupt" note
come from the Brick Bases section of the same file at the same commit, used with the same permission. The checks and the
note texts are pd2rX's own; no filter rule or filter text is included.

## Item notes: craft levels, boss checklist, weapon swap and skill totals

The affix level wanted on each kind of craft base, the stats advised on the Voidstone, the Vision of Terror and the
Shadow of Hatred, and the skills and character level limits of the "Weapon swap:" note are numbers of Erazure's loot
filter (FiltersBy-Erazure/PD2-Loot-Filter, `Erazure-Main.filter` at commit dd84bfbde06d9bf552e36c55a8881de49f34183b), used
with Erazure's permission. The +4 limit of the skill "Total:" line is a number of Vylens's loot filter
(Vylens/Vylens-PD2-Filter, `Vylens.filter` at commit c5cee68b4c458e05edcc6715cfd00ce49ce26915), used with Vylens's
permission. The code and the note texts are pd2rX's own; no filter rule or filter text is included.

## Ground tags: sell value and vendor limits

The gold, character level and affix level limits of the `$` sell tag and the `($)` vendor tag, and the item kinds they
apply to, come from the High Sell Value Tag and Low Cost Vendor Tag sections of Erazure's loot filter
(FiltersBy-Erazure/PD2-Loot-Filter, `Erazure-Main.filter` at commit dd84bfbde06d9bf552e36c55a8881de49f34183b), used with
Erazure's permission. The code and the tag texts are pd2rX's own; no filter rule or filter text is included.

## Item notes: map danger limits

The limits that turn a map's roll red or purple are the numbers of the map warnings in Erazure's loot filter
(FiltersBy-Erazure/PD2-Loot-Filter, `Erazure-Main.filter` at commit dd84bfbde06d9bf552e36c55a8881de49f34183b), used with
Erazure's permission, matched by effect to pd2rX's rolls. Only the numbers are taken: no filter rule, filter text or
filter code.

## Item notes: top roll and jewel highlights

The limits of the highlights for high enhanced damage, the Amplify Damage and Lower Resist procs, damage reduction,
maximum resistances and jewels are numbers of Erazure's loot filter (FiltersBy-Erazure/PD2-Loot-Filter,
`Erazure-Main.filter` at commit dd84bfbde06d9bf552e36c55a8881de49f34183b), used with Erazure's permission. The code is
pd2rX's own; no filter rule or filter text is included.
