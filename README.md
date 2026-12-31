<p align="center">
  <img src="docs/images/readme-banner.png" alt="Project Diablo II: Resurrected" width="100%">
</p>

<h3 align="center">The Project Diablo II experience, rebuilt for Resurrected.</h3>

<p align="center">
  Accurate PD2 gameplay and mechanics, HD-remastered maps and endgame encounters.
</p>

<p align="center">
  <a href="https://github.com/Project-Resurrected/pd2-resurrected/releases"><img alt="Release: alpha 0.11.0" src="https://img.shields.io/badge/release-alpha%200.11.0-B58A54?style=flat-square&amp;labelColor=252127"></a>
  <img alt="Co-op: TCP/IP" src="https://img.shields.io/badge/co--op-TCP%2FIP-8E4B43?style=flat-square&amp;labelColor=252127">
  <a href="#install"><img alt="Platforms: Windows and Linux (Wine/Proton)" src="https://img.shields.io/badge/platforms-Windows%20%C2%B7%20Linux%20%28Wine%2FProton%29-455F78?style=flat-square&amp;labelColor=252127"></a>
  <a href="https://d2rloader.net/"><img alt="D2RLoader 1.4.2-beta" src="https://img.shields.io/badge/D2RLoader-1.4.2--beta-68636E?style=flat-square&amp;labelColor=252127"></a>
  <a href="https://brodiablo.github.io/pd2rX/wheel/"><img alt="Wheel of Fate — 230 builds" src="https://img.shields.io/badge/Wheel_of_Fate-230_builds-8E4B43?style=flat-square&amp;labelColor=252127"></a>
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-367C73?style=flat-square&amp;labelColor=252127"></a>
  <a href="https://discord.com/invite/KWGqVxmpDR"><img alt="Discord" src="https://img.shields.io/badge/-Discord-5865F2?style=flat&amp;logo=discord&amp;logoColor=white&amp;labelColor=222226"></a>
</p>

<p align="center">
  <strong><a href="pd2rx/docs/install.md">Install pd2rX</a></strong>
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

## Community Tools

### [Wheel of Fate](https://brodiablo.github.io/pd2rX/wheel/)

Let fate pick your next pd2rX character from **230 builds across all eight classes**, including the Warlock.

Choose solo mapping, group play, boss killing or a fresh season start. Filter by Hiim’s and DarkHumility’s recommendations, add an optional challenge, then spin to see your build’s specialties and available guides. Warlock picks are provisional.

**[Spin the Wheel](https://brodiablo.github.io/pd2rX/wheel/)**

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

pd2rX installs only through the **pd2rX launcher**: there is no archive to download or unpack. The Resurrected launcher and PD2R's releases install PD2Resurrected, not pd2rX. The full player guide is [Install, update and repair pd2rX](pd2rx/docs/install.md).

1. Download the pd2rX launcher installer (`..._x64-setup.exe`) from the [launcher's Latest release](https://github.com/BRODIABLO/resurrected-launcher/releases/latest) (pending: nothing is published yet) and run it.
2. Install [D2RLoader 1.4.2-beta](https://d2rloader.net/download.html). pd2rX supports that exact version; the launcher tells you if it is missing or the wrong one.
3. Start the launcher, point it at your Diablo II: Resurrected folder, choose pd2rX and press **Install**. Acknowledge the save notice, then press **Play**. Choose **Reign of the Warlock** when creating a character to play the full PD2 gameplay port.

<details>
<summary>Game versions, disk space, saves, and updates</summary>

- Supported D2R version: **3.4.0 (build 95032)** with Reign of the Warlock. The installed mod takes about **24.5 GB**.
- **Saves:** pd2rX keeps its own `mods\pd2rX` folder and its own saves in `%USERPROFILE%\Saved Games\Diablo II Resurrected\mods\pd2rX\`. The launcher never touches them, and an installed PD2Resurrected and its saves stay untouched.
- **Updating?** Alpha updates can break save compatibility. Back up the whole `Saved Games\...\mods\pd2rX\` folder, then press **Update** in the launcher. It downloads only what changed and keeps your edited settings and loot filters. **Repair** in the **⋯** menu next to **Play** restores damaged files.
- **Already have a manual install?** Back up your saves, then press **Install** in the launcher and choose **Clean install** when it reports conflicts. The old files go to a backup folder. See the [transition steps](pd2rx/docs/install.md#already-have-a-manual-pd2rx-install).
- **Coming from an older loader?** Read the [loader migration notes](docs/loader-1.4.md) before opening your saves. They are PD2R's page: wherever it says 1.4.0-beta, pd2rX needs 1.4.2-beta.
</details>

**Ragdoll Physics:** pd2rX includes [D2R Ragdoll Physics Mod](https://www.nexusmods.com/diablo2resurrected/mods/1402) 1.1.0 by 4Spartah, bundled with his permission, which adds ragdoll deaths and hit reactions. Offline only. If you installed it before in the game's own `d2rloader/plugins` folder, remove that copy so it does not load twice. pd2rX's Ragdoll Launch plugin (permission from 4Spartah) throws the kills of Apocalypse, Fissure and Leap Attack almost straight up, and those of Meteor, Volcano and Corpse Explosion up and out.

**Linux:** [Installation guide for Wine and Proton](docs/linux.md). It is PD2R's page: wherever it says 1.4.0-beta, pd2rX needs 1.4.2-beta.

## Roadmap

![2026–2027 development roadmap. The first four milestones are Core Gameplay, Core Endgame, HD Remastered PD2 Maps, and Play with Friends.](docs/roadmap-art/development-roadmap-guilds.png)

[Technical roadmap](docs/roadmap.md)

## Make it yours

- **Loot filters:** Press **Esc → Loot Filter** in HD mode to switch profiles or turn filtering off. Want your own? Try the [filter builder](https://project-resurrected.github.io/pd2r-lootfilter/).
- **Controller:** See the [controls and support notes](docs/controller.md).
- **Coming from PD2?** See the [known differences](docs/deviations/README.md). PD2R keeps D2R’s Terror Zones and Uber Ancients and doesn’t include PD2’s PvP modes.

## Help improve PD2R

[Report a bug](https://github.com/Project-Resurrected/pd2-resurrected/issues/new/choose) · [Contribute](CONTRIBUTING.md)

Our code is [MIT-licensed](LICENSE). Game assets and bundled third-party plugins have separate terms; see [NOTICE.md](NOTICE.md).
