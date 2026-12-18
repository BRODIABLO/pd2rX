<p align="center">
  <img src="docs/images/readme-banner.svg" alt="Project Diablo II: Resurrected" width="100%">
</p>

<h3 align="center">The Project Diablo II experience, rebuilt for Resurrected.</h3>

<p align="center">
  Accurate PD2 gameplay and mechanics, HD-remastered maps and endgame encounters.
</p>

<p align="center">
  <a href="https://github.com/synpoox/pd2-resurrected/releases"><img alt="Release: alpha 0.9.0" src="https://img.shields.io/badge/release-alpha%200.9.0-B58A54?style=flat-square&amp;labelColor=252127"></a>
  <img alt="Co-op: TCP/IP" src="https://img.shields.io/badge/co--op-TCP%2FIP-8E4B43?style=flat-square&amp;labelColor=252127">
  <a href="#install"><img alt="Platforms: Windows and Linux (Wine/Proton)" src="https://img.shields.io/badge/platforms-Windows%20%C2%B7%20Linux%20%28Wine%2FProton%29-455F78?style=flat-square&amp;labelColor=252127"></a>
  <a href="https://d2rloader.net/"><img alt="D2RLoader 1.4.0-beta" src="https://img.shields.io/badge/D2RLoader-1.4.0--beta-68636E?style=flat-square&amp;labelColor=252127"></a>
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-367C73?style=flat-square&amp;labelColor=252127"></a>
  <a href="https://discord.com/invite/KWGqVxmpDR"><img alt="Discord" src="https://img.shields.io/badge/-Discord-5865F2?style=flat&amp;logo=discord&amp;logoColor=white&amp;labelColor=222226"></a>
</p>

<p align="center">
  <strong><a href="https://github.com/BRODIABLO/pd2rX/releases/latest">Download pd2rX</a></strong>
  &nbsp;·&nbsp; <a href="https://discord.com/invite/KWGqVxmpDR">Join Discord</a>
</p>

<p align="center">
  <a href="#install">Installation</a> ·
  <a href="#roadmap">Roadmap</a> ·
  <a href="CHANGELOG.md">Changelog</a> ·
  <a href="docs/deviations.md">Known differences</a>
</p>

---

> [!IMPORTANT]
> **Alpha software.** Back up characters before updating; save compatibility is not guaranteed. Bugs and incomplete functionality may remain.

![Rathma and Mendeln fighting together in the final Void arena, with Rathma’s blue flame walls.](https://github.com/user-attachments/assets/df987b8c-f9ab-46bb-b2e7-87f22d958b39)

## What you can play

- **Run PD2 maps in HD.** Clear dense packs, take on map events, and hunt bosses across remastered areas like Ancestral Trial.
- **Fight the endgame bosses.** Take on Diablo Clone, Rathma, Lucion, and more. Rathma and Lucion have new models and effects.
- **Build and gear up the PD2 way.** Make builds around PD2’s skill and item changes, corrupt gear in the Cube, and pick a loot filter that fits where you are, from leveling to endgame.
- **Play solo or bring a friend.** Co-op uses D2RLoader’s TCP/IP multiplayer.

| Ancestral Trial in HD | Lucion in TCP/IP co-op |
| --- | --- |
| ![Combat amid the ice cliffs of Ancestral Trial.](https://github.com/user-attachments/assets/0f9458bf-f2b3-41e5-86ad-a550782ed49e) | ![Two players face Lucion as he casts in the arena.](https://github.com/user-attachments/assets/17363a1a-94e4-4ceb-b1ba-939a486fd305) |

| Sacrifice Altar | Rolled Shadows of Westmarch map |
| --- | --- |
| [![A corrupted amulet sits in the Sacrifice Altar’s amulet slot.](https://github.com/user-attachments/assets/b4a008e0-9701-4bd3-811e-837d2b06ae17)](https://github.com/user-attachments/assets/b4a008e0-9701-4bd3-811e-837d2b06ae17) | [![A rare Shadows of Westmarch map showing its tier, immunities, and rolled modifiers.](https://github.com/user-attachments/assets/2c978305-524a-4616-bb33-92e873f8262f)](https://github.com/user-attachments/assets/2c978305-524a-4616-bb33-92e873f8262f) |

## Install

pd2rX installs by hand from this repository's [Releases](https://github.com/BRODIABLO/pd2rX/releases). The Resurrected launcher and PD2R's releases install PD2Resurrected, not pd2rX.

1. Install [D2RLoader 1.4.0-beta](https://d2rloader.net/download.html). pd2rX currently requires that exact version.
2. From the latest [pd2rX release](https://github.com/BRODIABLO/pd2rX/releases/latest), download `pd2rX-<version>.7z`, not the `pack-*.7z` files.
3. Close the game and D2RLoader, then extract the archive into the game’s `mods` folder. You should have `mods\pd2rX\pd2rX.mpq`.
4. Set `default_mod = "pd2rX"` in `<D2R>\d2rloader\config\d2rloader.toml`, then start `D2RLoader.exe`. Choose **Reign of the Warlock** when creating a character to play the full PD2 gameplay port.

<details>
<summary>Game versions, disk space, saves, and updates</summary>

- Supported D2R versions: **3.4.0 or 3.3.0** with Reign of the Warlock. The installed mod takes about **24.5 GB**, plus room for the archive while you extract it.
- **Saves:** pd2rX keeps its own `mods\pd2rX` folder and its own saves in `%USERPROFILE%\Saved Games\Diablo II Resurrected\mods\pd2rX\`. An installed PD2Resurrected and its saves stay untouched.
- **Updating?** Alpha updates can break save compatibility. Close the game, back up the whole `Saved Games\...\mods\pd2rX\` folder, and move the old `mods\pd2rX` folder out of `mods`. Do not extract over it. Extract the new archive, copy back only your own settings from `d2rloader\config\`, then delete the old folder once your characters load.
- **Coming from an older loader?** Read the [loader migration notes](docs/loader-1.4.md) before opening your saves.
</details>

**Optional, Ragdoll Physics:** [D2R Ragdoll Physics Mod](https://www.nexusmods.com/diablo2resurrected/mods/1402) by 4Spartah adds ragdoll deaths and hit reactions. It is a separate download and is not bundled with pd2rX: take the D2RLoader edition from Nexus and follow its readme. Offline only; built for D2RLoader 1.3.1 and not yet tested with pd2rX.

**Linux:** [Installation guide for Wine and Proton](docs/linux.md).

## Roadmap

![2026–2027 development roadmap. The first four milestones are Core Gameplay, Core Endgame, HD Remastered PD2 Maps, and Play with Friends.](docs/roadmap-art/development-roadmap-guilds.png)

[Technical roadmap](docs/roadmap.md)

## Make it yours

- **Loot filters:** Press **Esc → Loot Filter** in HD mode to switch profiles or turn filtering off. Want your own? Try the [filter builder](https://synpoox.github.io/pd2r-lootfilter/).
- **Controller:** See the [controls and support notes](docs/controller.md).
- **Coming from PD2?** See the [known differences](docs/deviations/README.md). PD2R keeps D2R’s Terror Zones and Uber Ancients and doesn’t include PD2’s PvP modes.

## Help improve PD2R

[Report a bug](https://github.com/synpoox/pd2-resurrected/issues/new/choose) · [Contribute](CONTRIBUTING.md)

Our code is [MIT-licensed](LICENSE). Game assets and bundled third-party plugins have separate terms; see [NOTICE.md](NOTICE.md).
