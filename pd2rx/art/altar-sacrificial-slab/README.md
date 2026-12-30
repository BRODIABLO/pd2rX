# Dark Cathedral Sacrifice Altar

Vincent approved this sacrificial-slab artwork on 2026-12-30. It is the bloodier companion to the
Dark Cathedral Cube: carved black stone, pale iron and tarnished silver, crimson drainage channels, a broken circular altar around one empty amulet slot, and a carved basin and chains below it.

`source.png` retains the approved artwork with its painted title removed. The native layout already
draws **Sacrifice Altar** and the instruction text. Neither text nor the sacrifice button symbol is
baked into the background. `registration.json` records the source digest and the mechanical fit to
the existing game coordinates; `outputs.json` records both exported sprite digests.

## Native integration

Desktop and controller both use `PANEL\pd2rx\cathedral\altar_bg`. They share the same background
dimensions and local widget coordinates, unlike the Cube's two differently sized panels.

| Element | Coordinates or size |
| --- | --- |
| HD background | 1162 × 1507 |
| Low-end background | 581 × 753 |
| Single amulet cell | (529, 683), 98 × 98 |
| Sacrifice button | (520, 969), 117 × 116 |
| Native instruction area | (0, 300), 1162 × 160 |
| Native title area | (91, 64), 972 × 71 in the desktop HD profile |
| Desktop close button | (1075, 9), existing native resource |

Only the decorative `slot_bg` ImageWidget is removed from each HD layout. That widget would draw
the native paperdoll amulet backdrop over the approved empty recess. The actual InventoryGridWidget
is unchanged, including its name, 1 × 1 cell count, position, item size and gem-socket feedback.
All other layout bytes are preserved: title, prompt, button resources, click messages, controller
default focus, navigation and focus indicator. The shared inventory amulet sprite is not modified.

The existing R23 sacrifice button supplies its normal, pressed and hover frames. The controller
keeps its existing focus image and navigation; no new binding is introduced. The desktop retains
its native close button and hinge. The legacy Altar and all sacrifice gameplay code remain intact.

## Build

Build with the d2rAI-toolkit checkout that `toolkit.version` pins, Pillow, numpy and quicktex:

```sh
uv run --with numpy --with pillow --with quicktex python pd2rx/tools/build_altar_panel.py
python pd2rx/tools/build_altar_panel.py --check
```

The sprites ship as BC3 (SpA1 v61), a quarter of the raw size, through `pd2rx/tools/panel_bc3.py`. BC3 stores whole
4-pixel blocks, so each strip has 1 to 3 transparent guard pixels on the right and bottom. `--check` needs no quicktex: it
compares the shipped sprites with a fresh raw build. `pd2rx/tests/test_cathedral_panels.py` runs the same check.
