# Pyre Stash Search (pd2rX build)

`pyre-stashsearch.dll` is PyreFly's Pyre Stash Search with pd2rX's Compendium stash changes. It ships with the
copyright holder's permission (granted to the pd2rX owner), under PyreFly's [LICENSE](LICENSE). It is installed
through `companions/manifest.json` `project_files` in place of the stock release.

- Upstream: Pyre-Flies/D2R-Mods `734eda9d7a8c91fe6805df5b2313f76521321756` (release 2026.12.02.1), PluginSDK
  submodule `27491caea045acb3b1715ac13a95508c665163be`.
- Changes, applied in order by BRODIABLO/Diablo
  `plugin-dev/compatibility-check/experiments/pd2rx-shared-pages/build_candidate.py`: the Materials search
  (`tooltip-proof/build_materials_search.py`), the Search box in the stash footer (`tooltip-proof/footer_search.py`)
  and Shared paging that stops before the Compendium pages (`tooltip-proof/ten-tabs/optional/pyre-shared-pages.patch`).
  Then [shared-pages-1000.patch](shared-pages-1000.patch) (`git apply` in the staged source): paging, search and
  jumps continue past the reserved Maps and Bossing pages up to 1,000 Shared pages, with this checkout's
  `plugin/common/shared_pages.h` as `src/shared_pages.h`.
- Build: Visual Studio 2022 x64, Release. SHA-256 `50dbf5fd80a95fb580bc2c62d8fe20430b13124e2b52d39edfa7ecdc8592605e`.

Replace the DLL only with a rebuild from that source, and update the hash above in the same PR.
