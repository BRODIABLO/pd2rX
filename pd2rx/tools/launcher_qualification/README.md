# Launcher-only qualification of a pd2rX release

Proof, below hosted publication, that the launcher-only pipeline delivers a release (BRODIABLO/Diablo#1303). Nothing is
published; no real game folder or save is touched. Run it on the release runner's machine or a copy of it.

1. **Build** the way `release.yml`'s build job does: plugins, companions, `modkit build`, `mirror_base_bank.py`, `map_objects.py`, `native_lava_maps.py --require`,
   `prepare_release.py`, then the toolkit's `stage.py --config dist/release-stage.toml --game <D2R 3.4> --out <dist-1>` and
   its `release_validate.py <dist-1>` (`RESURRECTED_VALIDATE_RELEASE` = the launcher's `validate-release`, built from
   the launcher checkout with `cargo build --locked --example validate-release`). That is **R1**, the first release.
2. **R2 and R3**: change one Cathedral file under `out/data`, bump `mod.json`'s version (a changelog section and
   `release/notes/<version>.md` for it), publish R1 into the mock first (step 3, case `c1_bootstrap`), then stage again with
   `--previous-manifest <R1's release-manifest.json>` and `PYTHONPATH` set so the packager reads earlier packs from the
   mock. R3 repeats it with a changed shipped default. Revert the tree afterwards.
3. **Publish rehearsal**: `py -3 tools/release_publish_rehearsal.py --toolkit <pinned toolkit> --work <folder> --r1 <dist-1> --r2 <dist-2> --r3 <dist-3>`.
   The mock is `tools/release_mock_github.py`; `tools/tests/test_release_mock_github.py` tests it with no toolkit.
4. **Disposable install harness**: copy `qual_pd2rx.rs` into a disposable launcher worktree's `src-tauri/tests/` (never into
   the launcher repository) and run
   `QUAL_R1=<dist-1> QUAL_R2=<dist-2> QUAL_R3=<dist-3> cargo test --test qual_pd2rx -- --nocapture`. It uses the launcher's
   install engine, its fixture HTTPS server and temporary folders, and prints one `QUAL|<phase>|<facts>` line per phase.

The hosted run, the signed installer and the game itself are separate proof levels this folder does not cover.
