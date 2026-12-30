# Dark Cathedral Cube reliquary

Vincent approved this new Cube design on 2026-12-30: black carved stone, pale iron and tarnished silver,
crimson stained glass above the grid, and a quieter geometric relief below it. The source is the artwork
made for this request, retained as `source.png`; `registration.json` records how it fits the native panels.
It follows the existing Dark Cathedral UI documented in
[`pd2rx/docs/dark-cathedral-ui`](../../docs/dark-cathedral-ui/README.md), whose earlier handoff was tracked by
[BRODIABLO/Diablo#1313](https://github.com/BRODIABLO/Diablo/issues/1313).

## Native layers

The artwork is the background only. The game still draws the localized `@box` title, items, socket
feedback, stack counts, tooltips, Transmute and close buttons, and the two existing flourish animations.
The background contains no title or button symbol. Both layouts change only their background filename;
widget coordinates, messages, navigation and the approved R23 button resources stay as they were.

| Panel | Background | Low-end background | Grid origin | Cell size | Transmute origin |
| --- | --- | --- | --- | --- | --- |
| Desktop | 1162 × 1507 | 581 × 753 | (382, 534) | 98 × 98 | (520, 969) |
| Controller | 1302 × 1414 | 651 × 707 | (449, 448) | 98 × 98 | (589, 882) |

Both grids have four rows and four columns. The controller artwork is registered separately to its
native grid and button positions. The background sizes are texture dimensions; the game applies its
usual UI scaling to the art and native widgets together.

The old `panel/horadric_cube/horadriccube_bg` files stay: `tools/pd2_panels.py` reads them. The embedded Cube in the
advanced stash is separate art.

## Build

Build with the d2rAI-toolkit checkout that `toolkit.version` pins, Pillow, numpy and quicktex:

```sh
uv run --with numpy --with pillow --with quicktex python pd2rx/tools/build_cube_reliquary.py
python pd2rx/tools/build_cube_reliquary.py --check
```

The sprites ship as BC3 (SpA1 v61), a quarter of the raw size, through `pd2rx/tools/panel_bc3.py`. BC3 stores whole
4-pixel blocks, so each strip has 1 to 3 transparent guard pixels on the right and bottom. `--check` needs no quicktex: it
compares the shipped sprites with a fresh raw build. `pd2rx/tests/test_cathedral_panels.py` runs the same check.

The four generated sprites are `cube_reliquary_bg` and `cube_reliquary_controller_bg`, each with its `.lowend` twin, in
`files/data/hd/global/ui/panel/pd2rx/cathedral/`.
