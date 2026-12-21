# D2R Ragdoll Physics Mod (4Spartah)

`d2r-ragdoll.dll` is 4Spartah's D2R Ragdoll Physics Mod 1.1.0 for D2RLoader, unmodified:
SHA-256 `9a1a7f08bdc4ccfb864b30c4f742150d79780145677aef37559f2bb3769be3c7`, PE stamp `0x6B046441`.
`README.txt` is the author's README from the same release, byte for byte.

pd2rX ships both because 4Spartah allowed it: the add-on (2026-12-18) and this DLL inside pd2rX (confirmed by Vincent
2026-12-21). His README's license forbids redistribution otherwise. Do not modify, rebuild or replace these files.

The companion manifest installs the DLL as `d2rloader/plugins/zz-d2r-ragdoll.dll` in the mod folder and the README as
`licenses/d2r-ragdoll/README.txt`. The `zz-` prefix only changes the load order: D2RLoader loads a mod folder's plugins
in file-name order, and this DLL hooks the game's `GetServerUnit` (RVA `0x48FE80`), whose entry bytes Buff HUD, Auto
Pickup, Auto Waypoint and the test harness check when they load. Loaded last, it hooks after those checks pass. pd2rX's Ragdoll Launch (`plugin/ragdoll-launch/`) hooks this exact build; another
version turns Ragdoll Launch off. Update both together.
