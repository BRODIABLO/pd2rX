# Unique HD inventory icons (BRODIABLO/Diablo#1274)

53 HD inventory icons, one per unique, named after the unique, RGBA with a transparent background.

- **52 icons** are Vincent's redesigns, made with ChatGPT image generation from Blizzard's D2R base-item sprites. Each is
  cropped to its artwork, scaled uniformly and centred on its slot's canvas (98 px per inventory cell).
- **Arkaine's Valor** is still the earlier remaster of the item's classic inventory sprite, restored from PD2's file and
  made with Codex (`pd2-unique-HD-Codex` handoff, December 2026).

The 8 unique maps of that handoff are left out: they keep their tier icons (synpoox/pd2-resurrected#2814).

`pd2rx/tools/make_unique_icons.py` turns these PNGs into the game's sprites and points each unique at its sprite.
Replace a PNG here and rerun it to change an icon.
