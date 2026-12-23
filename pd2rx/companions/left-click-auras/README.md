# Left Click Auras (Synpoo), pd2rX build

`left-click-auras.dll` 0.1.2-pd2rx.1, SHA-256 `9db9e7379366be7ee20a4ca91db271d9587a0463f117bb17a3761d23384acd9e`: Synpoo's MIT plugin 0.1.1 from
[synpoox/d2r-tools](https://github.com/synpoox/d2r-tools/tree/3184b935d9946dcde2a0cb51d9ddc2cdcf7b5acf/plugins/left-click-auras)
(commit `3184b935`), changed by pd2rX to run on D2RLoader 1.4.2 (BRODIABLO/Diablo#1437). `LICENSE` and `NOTICE.txt` (the original's `NOTICE.md`) are
Synpoo's, unchanged. The source, its build script and the list of changes are in `BRODIABLO/Diablo`,
`plugin-dev/left-click-auras/`.

It installs as `d2rloader/plugins/left-click-auras.dll`, the name of the release it replaces, and reads the same
`d2rloader/config/left-click-auras.toml`. To change it, rebuild it there, copy the DLL here, and update its hash here,
in `tools/tests/test_no_game_files.py` and in `pd2rx/customizations/left-click-auras.toml`.
