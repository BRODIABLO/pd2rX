# Install, update and repair pd2rX

pd2rX installs only through the **pd2rX launcher**. There is no complete archive to download or unpack: the launcher
fetches pd2rX as content packs, checks each one against published hashes, and updates only the packs that changed.
PD2R's launcher and releases install PD2Resurrected, not pd2rX.

> **Pending.** Nothing is published yet. The links below go live with the first launcher and pd2rX releases; until
> then they return "not found".

## Get the launcher

1. Open the launcher's release page: [BRODIABLO/resurrected-launcher, Latest](https://github.com/BRODIABLO/resurrected-launcher/releases/latest)
   (pending: no launcher release exists yet).
2. Download the installer, the file that ends in `_x64-setup.exe`. Ignore the `.sig` file and `latest.json`: the
   launcher uses them to update itself. The `pd2rX` page at
   [BRODIABLO/pd2rX Releases](https://github.com/BRODIABLO/pd2rX/releases) (pending) holds only the content packs the
   launcher downloads; do not download anything there by hand.
3. Run the installer. It installs for your user only and needs no administrator rights. It is not Authenticode-signed,
   so Windows SmartScreen may warn you: choose **More info**, then **Run anyway**.

**Needs:** Windows 10 (22H2) or Windows 11, 64-bit; your own Diablo II: Resurrected 3.4.0 (build 95032) with Reign of the
Warlock; [D2RLoader](https://d2rloader.net/download.html) 1.4.2-beta (pd2rX supports that exact version, and the launcher tells you if it is missing
or the wrong one); about **24.5 GB** of free disk space; and an internet connection to install and update.
Linux players use the [Wine and Proton guide](../../docs/linux.md). It is PD2R's page: wherever it says 1.4.0-beta, pd2rX needs 1.4.2-beta.

## Install

1. Start the launcher and point it at your Diablo II: Resurrected folder when it asks.
2. Choose pd2rX and press **Install**.
3. pd2rX breaks saves (it uses save format 2 with D2RLoader 1.4). Before the install starts the launcher shows a
   notice and asks you to confirm it. Read it, back up your saves first (see [Saves](#settings-and-saves)), then
   acknowledge it.
4. When the install finishes, press **Play**.

## Update

- The launcher shows a new pd2rX release as an update. Press **Update**.
- An update downloads only the packs whose files changed. A release with no changed content downloads nothing.
- A release that breaks saves asks you to acknowledge it first, and a save that has moved to a newer format cannot go
  back to an older pd2rX. Back up before you update.
- A failed or cancelled update rolls back.
- The launcher updates itself from the release page you downloaded it from. You never download it again by hand.

## Repair

If the game does not start or files look damaged, open the **⋯** menu next to **Play** and choose **Repair**. Repair
restores missing or damaged pd2rX files and keeps your saves, loot filters and settings.

If the launcher cannot reach its catalog for a moment, it keeps the last catalog it fetched.

## Settings and saves

- **Settings you edit are kept.** An update or repair keeps your edited `d2rloader\config\d2rloader.toml`,
  `d2rloader\config\loot-filter.toml` and the filter profiles in `d2rloader\config\filter\`. A shipped setting you
  never changed is upgraded to the new default.
- **Loot filter.** pd2rX has its own loot filter plugin, Ruff Loot Filter. An update puts it in place of the earlier one
  and keeps your chosen profile, your switches and your own filter files.
- **A kept file that lacks a setting.** pd2rX adds each setting it depends on at game start, keeps the values you set
  and the old file as `d2rloader.toml.bak` (then `.bak2` to `.bak9`), and asks you to restart once. A key that is only
  commented out counts as missing: your line stays and a live one follows it. To turn one of these settings off, set it
  to another value. The exceptions are `add_shared_tabs` below 19 and `set_materials_limit` below 255, which are raised.
- **A required setting.** pd2rX needs `d2rcore.save_format.mode = "extended"` in `d2rloader.toml`. If an edited file
  breaks a required setting, the launcher reports it before anything changes.
- **Saves are never touched.** They live in
  `%USERPROFILE%\Saved Games\Diablo II Resurrected\mods\pd2rX\`, outside the install folder. Install, update, repair,
  clean install and uninstall leave them alone. The launcher's Settings page opens that folder.
- **Your own files.** Files you add inside `mods\pd2rX` that pd2rX does not ship, such as a personal plugin, are left
  in place by install, update and repair. A Clean install is the exception, described below.
- An installed PD2Resurrected and its saves stay untouched: pd2rX has its own `mods\pd2rX` folder and its own saves.

## Already have a manual pd2rX install?

An older pd2rX that you unpacked by hand is not known to the launcher. The launcher never overwrites it silently:

1. **Back up your saves.** Copy `%USERPROFILE%\Saved Games\Diablo II Resurrected\mods\pd2rX\` somewhere safe (the
   launcher's Settings page opens it). The launcher does not change that folder, but the save format change is not
   reversible.
2. Install the pd2rX launcher, point it at your D2R folder, and press **Install**.
3. If the launcher reports conflicts (an older pd2rX is there), choose **Clean install**. The old files go to a
   `.resurrected-clean-install-backup` folder next to `mods\pd2rX`, and the launcher lists any edited setting it
   resets to the pd2rX default before you confirm.
4. Acknowledge the save notice.
5. Open the backup folder (Settings has a link) and copy back what you still want: personal plugins and extra files
   that you added. Settings you edited that do not conflict with a required setting are carried forward.

Only an install that exactly matches the current release is adopted as it is. In practice a manual install is an
older build, so expect to use **Clean install**.

Known gap: a Clean install treats an untouched older `loot-filter.toml` or filter profile from an unpublished manual
build as your edit and keeps it. Nothing is lost. To get the new default, delete that file and run **Repair**.
