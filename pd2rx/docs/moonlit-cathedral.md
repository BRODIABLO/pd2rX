# Moonlit Cathedral · 12D.15

HD character creation uses the approved 12D.13 environment with the 12D.14 sky. [Moonrise](moonrise.md) keeps the act-independent selection scene. The private production masters, registration provenance and offline comparisons are in the owner's Moonlit Cathedral project. No source file from that project or from scratch is needed to install the committed payload. Keep the assets private pending rights review.

## Loading

- The character selection layout preloads 310 off-screen images. Its existing roster, Compendium, Lightning UI and act routing remain intact. The creation layout places matching animated widgets before Camera and the one-shot MC5Reveal after the other controls. Preserve their order, names, offsets and frame values on UI merges.
- The creation camera keeps 47 degrees and the native transform. Its expanded frustum encloses the custom environment. The visibility file resolves the creation preset, model and texture registrations and local particles. Keep the single mc12d9_brazier_core with the 11E hearth, separate doorway votive, three burning windows and their smoke.
- The 16-second sky uses 136 HD strips and 136 low-end counterparts. The final 4.6-second blend joins moving cloud fields before the natural tail. Lightning timing is unchanged. The overlays use the 12D.15 ABI 5 clock with its embedded 20-second flock and 12-second lunar track. The companion only draws on a 3840 by 2160 canvas and uses the loader's Widgets, Threads and Overlay services. Controller layouts and other resolutions have no separate qualification.
- companions/manifest.json maps the pinned local DLL through project_files. See [clock source](../companions/cathedral/README.md). No extra download or second manual plugin copy is required for Cathedral. The 12D.15 clock needs a new runtime check before release.

## Upgrade checks

The inventory in pd2rx/art/moonlit-cathedral/index.json hashes the 754 private data files and companion. It also pins the two ordered widget groups and resolved records for the 71 model and 54 texture additions. The shared indexes must retain unrelated registrations. Never take the production archive's entire LOD file, which has seven unrelated player and enemy differences. Merge only the Cathedral entries and regenerate the integration inventory after intentional changes.

Run the following with the repository's pinned toolkit.

    python -B -m unittest pd2rx.tests.test_moonlit_cathedral pd2rx.tests.test_moonrise pd2rx.tests.test_mr_helmet_fit
    python -B pd2rx/tools/check_customizations.py

The new data occupies about 5.9 GB before compression. Test complete package size and transport before publication. The change introduces no new table rows, string IDs or save format. To roll back a future install, restore the previous complete pd2rX package and plugin inventory. Removing only the clock leaves the reveal and animation widgets behind.

## Runtime acceptance

The approved 12D.14 scene used the earlier clock. Verify a cold entry and a return visit with the hardened clock. With separate authorization, use an isolated slot, save isolation, native 4K and the complete companion stack. Observe Moonrise, enter creation without choosing a class, check the reveal and watch at least three 16-second sky cycles. Check the whole lineup, connected coal fire, windows, smoke and UI. Compare logs and restore the slot with hashes. Do not infer physical presentation timing from the clock log.

## 12D.16 offline storage

Keep both approved SpA1 v31 variants in the release. The 310 paired strips can be stored more compactly for offline transfer. The game and the launcher have no MC16 decoder. Never copy MC16 files into the staged mod or count backup savings toward either release gate.

Use Python with NumPy from the project test environment. From the repository root, choose two new directories outside the checkout. Replace BACKUP and RESTORED with their paths.

    python -B pd2rx/tools/cathedral_storage.py encode files/data/hd/global/ui/mc12d6 BACKUP
    python -B pd2rx/tools/cathedral_storage.py decode BACKUP RESTORED
    python -B -m unittest pd2rx.tests.test_cathedral_storage pd2rx.tests.test_moonlit_cathedral

Archive BACKUP with lossless compression. Keep the matching integration index with the project revision. The tool validates each pair against that index. After any failure, discard the incomplete output and retry in a new directory.

Each MC16 file holds the four-byte magic, original 40-byte HD header and unsigned temporal differences modulo 256 in channel, row, stride-column, frame order. Frame zero is literal. The full stride includes the rolled neighbor columns. The low-end image uses the visible width only and rounds each 2 by 2 RGBA sum with (sum + 2) // 4. Encoding fails if either reconstructed file differs by even one byte. Keep the approved originals independently.
