# Customization

What you can change in pd2rX. The other options on the game's own screens are Diablo II: Resurrected's. <!-- only the rows pd2rX adds are listed -->

## Options > Gameplay

The three mercenary rows are under Mercenary Potions. A click on a row applies at once. <!-- plugin/settings-host/plugin.cpp header -->

| Setting | What it does | Default |
|---|---|---|
| Item Notes | Extra lines on items: recipes, runewords that fit and more. Off, Hold key (hold Ctrl) or Always. See [[Item Notes]]. | Hold key | <!-- plugin/core-ui/item_notes/item_notes.cpp AddRow; plugin/common/item_notes/mode.h DefaultMode -->
| Mercenary drinks potions | Your mercenary drinks from their own potion belt. See [[pd2rX Mercenaries]]. | On | <!-- plugin/merc-belt/plugin.cpp AddRows -->
| Healing potion below life % | They drink a healing potion under this much life. Steps of 5; 0 never drinks one. | 50 | <!-- AddRows; gameplayoptionspanelhd.json increment and tooltip; merc-belt/policy.hpp Settings -->
| Rejuvenation potion below life % | The same for a rejuvenation potion. Steps of 5. | 25 | <!-- same -->

## Options > Controls

| Action | What it does | Default key |
|---|---|---|
| A Darker Atmosphere: on / off | Turns the weather and darkness on or off. See [[Appearance and Sound]]. | Ctrl+H | <!-- plugin/horror-night/horror_night.cpp RegisterToggleKey -->
| Inspect pet | Shows the gear of the nearest Shadow Warrior or Shadow Master. See [[Companions]]. | 9 | <!-- plugin/core-ui/shadow_inspect_parts/shadow_inspect.cpp RegisterAction -->
| MapSense: Toggle Reveal Map | See [[Maps and MapSense]]. | F11 | <!-- seen in game, cause in BRODIABLO/Diablo#2234 -->
| MapSense: Toggle MapSense Settings, MapSense Toggle Hide/Show Menu | See [[Maps and MapSense]]. | None | <!-- as on Maps and MapSense: Suite mapsense RegisterInputActions -->
| Deposit Materials | With the stash open, moves gems, runes, materials, maps, boss items and gold to the stash. See [[Stash and Inventory]]. | Shift+D | <!-- plugin/stash-page-grid/README.md "Deposit Materials" -->
| Toggle Floating Damage | Turns the damage numbers on or off. See [[Quality of Life]]. | Shift+Z | <!-- Suite b30cbad9 plugins/floating-damage/src/plugin.cpp RegisterInputAction -->
| Auto Pickup Settings | Opens the window where you choose what is picked up for you. See [[Quality of Life]]. | Ctrl+P | <!-- plugin/auto-pickup/README.md "Ctrl+P"; picker_ui.hpp ActionRegistration "item-picker", the name is in the shipped DLL -->

## Other places

- Loot filter: choose a profile and its effects at Esc > Loot Filter. See [[Loot Filter]].
- Map: the MapSense panel. See [[Maps and MapSense]].
- Automatic pickup: press Ctrl+P. See [[Quality of Life]].

## Files you can edit

An update or repair keeps your edits to d2rloader.toml, loot-filter.toml and the filter profiles in the filter folder, all in d2rloader\config. <!-- pd2rx/docs/install.md "Settings and saves" -->

The ragdoll physics by 4Spartah has its settings in mods\pd2rX\d2rloader\config\d2r-ragdoll.toml. The game creates it on the first start. Restart the game after you change it. <!-- pd2rx/companions/d2r-ragdoll/README.txt SETTINGS -->

| Setting | What it does | Default |
|---|---|---|
| enabled | The whole ragdoll mod on or off. | true |
| throw_strength | How hard bodies and scenery are thrown, from 50 to 150 percent. | 100 |
| max_wind_corpses | Corpses one wind can carry, 1 to 128. 0 means winds carry none. | 16 |
| max_wind_scenery | Scenery pieces one wind can carry, 1 to 128. 0 means winds carry none. | 16 |
| max_wind_seconds | How long a wind carries something, 3 to 30 seconds. 0 means as long as the wind lasts. | 3 |
| corpses_fall | Corpses slide into chasms, lava and water. Turn it off if your skills need corpses. | true |
| whirlwind_carries | Whirlwind picks up corpses and scenery. When off, it only pushes them. | true |
| zoom_key | What the Zoom key does: zoom_slow_motion, slow_motion or zoom (the game's own). | zoom_slow_motion |
| kill_cam | Experimental. After you kill the last enemy on the screen in a bigger fight, the camera shows the body falling in slow motion. | false |
| kill_cam_orbit | The camera circles once around the body during a kill cam shot. | true |
| kill_cam_pause_seconds | The shortest time between two kill cam shots, 5 to 300 seconds. | 60 |

To turn off the protection after a loading screen, set enabled = false under [safe_loading] in the core rules file, core-rules.toml. The game creates it on the first start, and a change works at once. See [[Quality of Life]]. <!-- plugin/core-rules/skill/safe_arrival.cpp DefaultConfig -->

The item mouse shortcuts are in core-ui-hotkeys.toml. See [[Stash and Inventory]].

<!-- Left out, no doc says a player may edit them: auto-waypoint.toml, stash-page-grid.toml, ruffneckk-auto-pickup.toml,
ruffneckk-mapsense.toml, ruffneckk-cast-triggers.toml and ruffneckk-ethereal-item-rules.toml (modder settings),
horror-night.toml (storm direct hits). Left out: D2R's own option rows (not pd2rX's); the Esc > Loot Filter switches
(on the Loot Filter page's subject). PD2's page describes PD2 client files: none of its text is used. -->
