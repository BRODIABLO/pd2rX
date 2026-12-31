# Maps and MapSense

MapSense is the map helper that comes with pd2rX. <!-- FACTS "MapSense": companions/config/ruffneckk-mapsense.toml -->

## What it shows

All of this is on by default: <!-- ruffneckk-mapsense.toml [general] reveal_map, map_seed_selector; [monsters], [immunities], [missiles], [objects] -->
- The whole map.
- Monster markers and immunities.
- Missiles.
- Labels for exits, waypoints and shrines.
- A map seed picker.

## Settings

Change settings in the MapSense panel. Open it with the Open button of the MapSense box at the top right of the screen. You can move it. <!-- attempt 5a: companions/config/ruffneckk-mapsense.toml [menu] show_launcher=true; Suite imgui_settings_panel.cpp Open sets expanded; place and button: LIVE-1 A4 -->

MapSense has no hotkeys until you set them. In Options > Controls, under RuffnecKk Suite, you can bind Toggle Reveal Map, Toggle MapSense Settings and Toggle Hide/Show Menu. <!-- Suite a20e31d6 plugins/mapsense/src/plugin.cpp RegisterInputActions: all Key::None -->

## Waypoints

Walk near a waypoint to activate it. The game lights it and tells you. The distance is 20 map units (3 to 60 in the settings). Host and guest must use the same setting. <!-- companions/config/auto-waypoint.toml -->

Settings file: auto-waypoint.toml. <!-- same -->

## Drops

MapSense marks drops with a chat line and a pop-up. You can pick beams for other drops in its menu. Pul to Zod runes have these MapSense markers turned off, because the loot filter handles them. <!-- ruffneckk-mapsense.toml [drops], [drops.pillar], [drops.marker] r21..r33=false -->
