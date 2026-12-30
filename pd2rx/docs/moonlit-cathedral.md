# Moonlit Cathedral · 12D.15

HD character creation uses the approved 12D.13 environment with the 12D.14 sky. [Moonrise](moonrise.md) keeps the act-independent selection scene. The private production masters, registration provenance and offline comparisons are in the owner's Moonlit Cathedral project. No source file from that project or from scratch is needed to install the committed payload. Keep the assets private pending rights review.

## Loading

- The character selection layout preloads the 294 strips off screen. Keep it: D2R starts each animated strip's clock when its texture first loads, so strips that load on entering creation drift apart and show vertical bands and cut lightning. Loading them during the save-and-exit loading screen starts them together. Hide-and-show and reopening creation do not restart them, and the loader has no frame control (BRODIABLO/Diablo#1298). The creation layout places the 294 animated widgets before Camera and the one-shot MC5Reveal after the other controls. Preserve their order, names, offsets and frame values on UI merges.
- The creation camera keeps 47 degrees and the native transform. Its expanded frustum encloses the custom environment. The visibility file resolves the creation preset, model and texture registrations and local particles. Keep the single mc12d9_brazier_core with the 11E hearth, separate doorway votive, three burning windows and their smoke.
- The 16-second sky uses 136 HD strips and 136 low-end counterparts. The final 4.6-second blend joins moving cloud fields before the natural tail. Lightning timing is unchanged. The overlays use the 12D.15 ABI 5 clock with its embedded 20-second flock and 12-second lunar track. The companion draws at any client size: its tracks are in 3840 by 2160 pixels and scale with the client height, centred like the creation layout. It uses the loader's Widgets, Threads and Overlay services. Controller layouts and other resolutions have no separate qualification.
- companions/manifest.json maps the pinned local DLL through project_files. See [clock source](../companions/cathedral/README.md). No extra download or second manual plugin copy is required for Cathedral. The 12D.15 clock needs a new runtime check before release.

## Upgrade checks

The inventory in pd2rx/art/moonlit-cathedral/index.json hashes the 722 private data files and companion. It also pins the two ordered widget groups and resolved records for the 71 model and 54 texture additions. The shared indexes must retain unrelated registrations. Never take the production archive's entire LOD file, which has seven unrelated player and enemy differences. Merge only the Cathedral entries and regenerate the integration inventory after intentional changes.

Run the following with the repository's pinned toolkit.

    python -B -m unittest pd2rx.tests.test_moonlit_cathedral pd2rx.tests.test_moonrise pd2rx.tests.test_mr_helmet_fit
    python -B pd2rx/tools/check_customizations.py

The new data occupies about 1.07 GB (2.05 GB before the flame and storm strips became BC3, and 5.9 GB before the light strips went to half resolution and all strips to 30 fps). Test complete package size and transport before publication. The change introduces no new table rows, string IDs or save format. To roll back a future install, restore the previous complete pd2rX package and plugin inventory. Removing only the clock leaves the reveal and animation widgets behind.

## Runtime acceptance

The approved 12D.14 scene used the earlier clock. Verify a cold entry and a return visit with the hardened clock. With separate authorization, use an isolated slot, save isolation, native 4K and the complete companion stack. Observe Moonrise, enter creation without choosing a class, check the reveal and watch at least three 16-second sky cycles. Check the whole lineup, connected coal fire, windows, smoke and UI. Compare logs and restore the slot with hashes. Do not infer physical presentation timing from the clock log.

## Compressed strips

The 78 flame and 136 storm strips and their low-end twins are BC3 (`SpA1` version 61), which D2R reads directly, so they take a quarter of the space on disk and hold a quarter of the texture data. The 80 light strips stay uncompressed (version 31): they are 3 pixels wide and total 28 MB. The conversion keeps every frame and the resolution. Against the raw strips the average error is about 1 step in 255 (RGB weighted by alpha: flame 0.7, storm 1.4).

BC3 works in blocks of 4 by 4 pixels, so a strip's total width and height must be multiples of 4. Heights that were not have up to 3 fully transparent rows added at the bottom.

To compress a new raw strip, run this from the repository root, then regenerate the hashes in the integration index:

    uv run --with numpy --with quicktex python pd2rx/tools/compress_sprites.py cathedral RAW OUTPUT

Compress from raw strips, never from strips that are already BC3. The approved raw strips are in the Git history at 7dc8bf887. The earlier offline backup tool (`cathedral_storage.py`, MC16 files) only handled raw pairs and was removed.

## Half-resolution strips

The 80 light strips are stored at half resolution (BRODIABLO/Diablo#1298). The 78 flame and 136 storm strips stay at full resolution: Vincent rejected the softer half-resolution fire, and the half-resolution storm showed blocky moon edges and stepped clouds at 4K. At full resolution the original 310 strips held 4.27 GB of uncompressed RGBA, and character select then preloaded every frame. On 2026-12-19, slot 4 crashed at character select with system commit near its limit. Each half-resolution strip is the 2 by 2 box average of the approved strip, guard columns included: frame width 6 becomes 3 with one guard column, and 8 becomes 4 with none. Its visible pixels equal the approved low-end twin byte for byte. The creation panel doubles the `scale` of each light `MC5_0_*` widget, so the on-screen footprint is unchanged. Half of a 3-pixel frame is not a whole pixel, so a half-resolution strip's low-end twin is a byte copy of it.

## 30 fps strips

Every strip keeps 480 of its 1920 original frames, so new frame k is original frame 4k + 3, and the creation panel plays each `MC5_0_*` widget at 30 fps from frame 473 instead of 120 fps from frame 1895 (BRODIABLO/Diablo#1298). The loop still lasts 16 seconds and starts within 1/120 second of the original point. Vincent approved the 30 fps sky and fire at 4K on 2026-12-20. The cathedral-flight clock keeps its own 120 Hz timeline from the moment `MC5_0_0` appears and never reads the strip frame, so the flock and moon stay in step. The HD strips took 1.10 GB as RGBA, against 4.27 GB for the original scene. As BC3 the flame and storm strips now take 272 MB. On slot 4 at 1280 by 720, save and exit took about 4 seconds from the click to character select.

## Whole-pixel strip widths

D2R snaps each widget's edges to whole screen pixels. A strip whose width does not scale to a whole number of pixels overlaps its neighbour by one pixel at some seams, and over semi-transparent fire that pixel draws a bright vertical line. The tower explosion (`flame0` to `flame32`, widgets `MC5_0_216` to `MC5_0_248`) was 49 strips 8 layout pixels wide. That is 2.67 pixels at 1280 by 720 and 5.33 at 2560 by 1440, so it showed a grid of lines every 8 pixels at 720p (BRODIABLO/Diablo#1298). It is now 33 strips 12 pixels wide, which is 4, 6, 8 and 12 pixels at 720p, 1080p, 1440p and 4K. Each strip is laid out like the other full-resolution flames: 12 visible columns, then the right and left neighbour columns as rolled guards. That makes a 14-pixel stride and a 6720-pixel atlas, below the 8192-pixel width that stays safe for Options. The visible pixels equal the 49 approved strips byte for byte. The last strip's four columns past the explosion are transparent. Widgets `MC5_0_249` to `MC5_0_264` and files `flame33` to `flame48` no longer exist. Keep every new strip a multiple of 6 layout pixels wide (scale included). The other groups are 12, 18 and 96 pixels wide.
