# Lightning UI

Start with [Pass 6](pass6/README.md), the [acceptance ledger](pass6/ACCEPTANCE.csv) and [31 screen families](pass6/UI-COVERAGE.csv). [Pass 3](pass3/README.md) and [Pass 2](pass2/README.md) are historical inputs. Use the current verifier before preparing a new run.

## Mercenary equipment and hiring

The [mercenary receipt](mercenary.json) tracks four layout inputs, their resulting files and 22 unmodified sprites from pd2rX-Mercenary-Panels-Native-Codex.zip. The equipment overrides retain the Lightning slots, XP and stats. The two native HireMenuPanel layouts keep their selection messages, list offsets and scrolling. Desktop draws the new trim after the original clipping overlay. Controller overrides the trim and keeps a separate focus indicator.

Check both qualities on mouse and controller. Inspect empty and equipped slots, XP progress, costs and gold, selected and focused rows, and scrolling at both ends of the hiring list.

## Vendor C

The [ten inputs](vendor-c.json) use the four supplied sprite pairs unchanged from pd2rX-Vendor-C-Native-Sprites-Codex.zip (ae39a6830075f465de20f5c61e2f26b1ffac45a8d9571c0fa40af3f799346409). The HD layouts extend D2RLoader 1.4.1 (899d6cec1791a97d94997203b4c20afb7b94194a9dc0f2c4540914710668e882). Recheck the loader layouts when upgrading it.

The desktop grid ends at y=1213. The footer starts at y=1214 behind live controls. Controller hides the inherited footer and uses its own backgrounds. Check smith repair and repair all, trade and gambling refresh, the gold amount, item placement and controller focus in both qualities. Offline checks do not exercise live stock refresh or disabled states.

## HUD A and frameless loading

Use the four native files under `replacements/` in `pd2rX-HUD-A-Frameless-Loading-Codex.zip` (SHA-256 `b1db37ea59dad0898e8dc4066d2c91c43cc5fced5450b7e0752261bb9dba73ab`). The [hash list](hud-loading.json) maps their basenames to the exact override paths. Apply them after the earlier passes. The desktop HUD shell replaces the earlier tint. The inherited HD loading layout uses the same ten-stage atlas for both language routes. Controller HUD, dynamic overlays, timings and layouts stay unchanged.

## Character and Skill Tree backgrounds

After Pass 6, remove the Character title rule, its two roses and the bottom flourish on mouse and controller. Retain the central divider, stat rows and perimeter. Skill Tree loses only the mouse title rule. The controller already has plain stone there.

With the Pass 6 donor environment set, run `python -B pd2rx/tools/lightning_ui/panel_trim.py --before <frozen-pass6> --output <separate-directory>`. The [six before and after hashes](panel-trim.json) extend the existing receipts. Run `verify_corrections.py` on the integrated tree.

## Historical first correction pass

The original checkout was missing. Its existing branch codex/lightning-ui was checked out again at 946137f9. All 399 frozen files from the last UI-only test candidate were verified against their original hashes before restoration. Unrecorded local work cannot be reconstructed from those hashes. The cathedral experiments are separate and excluded. The accepted stash footer is preserved.

## Review

- ACCEPTANCE.csv tracks C01 through C10. The current results are offline only. Entries in coverage.csv with earlier game captures describe the previous candidate.
- corrections.json maps each change to its files. corrections-sha256.json overrides the original candidate-sha256.json for changed files. The registry and this documentation are separate.
- The local review gallery lives in the Diablo workspace under plugin-dev/pd2rx-compendium/testing/runs/20261216-lightning-ui/corrections/index.html. The composites show exported artwork without native text or gameplay widgets.
- Run `py -3.12 -B pd2rx/docs/lightning-ui/verify_corrections.py` and `py -3.12 -B pd2rx/tools/check_customizations.py` from the worktree.

## Exit confirmation

The [exit helper](../../companions/exit-art/exit.cpp) compares the native modal prompt with the localized QuitGameConfirmation string. It shows the illustration only on the matching modal. Build it in a Visual Studio 2022 x64 developer shell using `pd2rx\companions\exit-art\build.cmd <SDK-include> pd2rx\companions`. The SDK must provide D2RLPlugin/resource.h. The optional candidate places the result in the mod-local plugins folder. An ordinary files-only installation keeps the native modal without the illustration.

## Appearance and state contracts

PROJECT uses seven independently traced shapes from the supplied lettering reference. Original glyph assets were unavailable. Main and pause retain the native 20 FPS animation and its attached flames. Controller variants inherit the main asset names. The separate underline is absent. Difficulty preserves difficulty messages and hit areas.

Skills use branch-specific full-panel layers with compensating offsets for the original tree content. Validate the controller layer at its actual size, including the negative image origin, rank wells, General Skills and focus. The XP, inventory ornament and waypoint edits preserve their native interaction layouts.

Options use dedicated local aliases derived from current native settings, video, sound, key binding, calibration and controller layouts plus the worktree GameplayOptionsPanel. These preserve message routing and frame indices. Apply, Default and Discard inherit the normal and pressed states. Hover is frame 3 and disabled is frame 2. Checked toggle frames remain 4 through 6. Settings tabs keep active frame 0 and inactive frame 1. The shared Chronicle and stash resources are unchanged. Duplicate keys in imported layouts were removed after comparing their effective parsed values.

## Engraved Bronze exterior frames

The [frame pass](../../tools/lightning_ui/cinder.py) runs after resolving the active Lightning and Thin layers. It leaves the source artwork and its historical receipts intact. The source check renders and verifies the 64 HD/low-end pairs in memory. With `--candidate-output`, keep the sibling `<list>.frames/` directory with the candidate. The release workflow applies Bronze to the built player data before packaging. A raw copy of files/data does not include this step.

The [job ledger](../../lightning-ui/cinder/frames.json) pins the Engraved Bronze package, 126 supplied PNGs, local source digests, perimeter masks and outputs. The Sacrifice Altar reuses the matching skill panel frame in both resolutions. The generic panel and legacy controller settings field have no confirmed exterior consumer and are excluded. All changes live in the final composition layer under pd2rx. No upstream file is replaced.

The old cleanup masks remove pre-existing metal. Only the outer strips receive bronze, excluding the stone squares from the PNG corners. The controller mercenary has two additional nonopaque corner repairs. On HD mercenary panels the last transparent row or column is retained by dropping one central rail pixel. Controller stash wings stay outside the recorded rectangle. Difficulty and Compendium pieces use the complete parent coordinates to keep joins open. The cathedral, controls, tabs, slots and grids remain separate.

The current Pyre build maps Ctrl plus wheel up to the next public Shared page. Ctrl plus Shift keeps the existing parent-tab direction.

## Optional Thin build

Run `python -B pd2rx/docs/lightning-ui/verify_corrections.py` from this checkout for source and art verification without compiled plugins. Use Python 3.13 with Pillow and NumPy. The standard release runs independently of Thin and its six plugin inputs. The optional Thin composition replaces the two standalone banks and pins 3,126 Thin sprites, 162 other runtime files, six plugins and the [89 generated Cosmetics assets](cosmetics-sha256.json). The [runtime manifest](../../lightning-ui/runtime/manifest.json) checks all six DLLs. The current Shared changes have offline qualification only.

### Reproduce the reviewed candidate with the local input archive

Use a fresh pd2rX checkout with Git LFS assets. The build owner keeps the following immutable archive under the Diablo development home. It is an ignored local build product. Transfer the same archive separately for a second machine. No previous slot or game installation is required for this path. Run in PowerShell from the pd2rX checkout. Extraction into a clean checkout adds only the generated files. Keep the output list outside the checkout.

```powershell
$diablo = 'C:/Workspaces/Diablo'
$hash = '6ff39045b1280c1d516decaf5214176e86bfeb5df56fafdcefa89b9c345fb38d'
$zip = "$diablo/plugin-dev/compatibility-check/builds/$hash/lightning-ui-inputs.zip"
if ((Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash -ne $hash) { throw 'Wrong input archive' }
$inputs = Join-Path $env:TEMP "thin-$([guid]::NewGuid())"
Expand-Archive -LiteralPath $zip -DestinationPath $inputs
# Copy only the generated assets into a fresh tree. Refuse any existing destination.
foreach ($file in Get-ChildItem "$inputs/files" -Recurse -File) {
    $dest = Join-Path $PWD ($file.FullName.Substring($inputs.Length + 1))
    [System.IO.Directory]::CreateDirectory([System.IO.Path]::GetDirectoryName($dest)) | Out-Null
    [System.IO.File]::Copy($file.FullName, $dest, $false)
}
python -B pd2rx/docs/lightning-ui/verify_corrections.py --plugins "$inputs/plugins" --candidate-output "$inputs/candidate.json"
```

The verifier checks 4,023 distinct destinations including both altar resolutions and refuses an existing list. Keep the input directory in place while using the list. The optional `--diablo` flag additionally checks historical art donors and requires the original donor workspace.

### Rebuild all six DLLs

Use Visual Studio 2022 x64 Developer PowerShell (MSVC 19.44.35230, Windows SDK 10.0.26100.0), CMake 3.29 or newer with CTest, Git and Python 3.13. Use full clones with the following commits and initialize their submodules. Supply each path as shown below.

* `$mod` is this Lightning UI tree. Core is read from its Git objects at `9c037763c07ca4df1f6d0e300842018be43708a0`. Use a separate clean BRODIABLO/pd2rX checkout at `a100c5f14339db271282dd62213d809470ba3d9b` for `$catalogue`.
* `$diablo` is a clean BRODIABLO/Diablo checkout at `76b121df7b85a4f33171f8fd5d07f643c8e25604`. Apply the [eight-file build and test patch](../../lightning-ui/shared-pages.patch) once. Skip the apply step in a tree that already includes these fixes.
* `$coreToolkit` and `$compToolkit` are synpoox/d2rAI-toolkit at `39a33e97eeffb1eafd4c9d41c185476ffee547ae` and `fc2a44657d443be0086dd70c7e85589efb209b35` respectively.
* `$pyre` is Pyre-Flies/D2R-Mods at `734eda9d7a8c91fe6805df5b2313f76521321756` with third_party/D2RLoader-PluginSDK at `27491caea045acb3b1715ac13a95508c665163be`. Staging reads the original Git archive and applies the footer, Materials and Shared changes in order.
* `$inputs/native_preview.h` is the qualified 1.4.1 header (SHA-256 `88eec9ab150ea2cbc929d95449ff49fa2c1377008ec80ffdb5f39add2ca66419`) in the archive above. To regenerate it instead, omit `--preview` and provide both original mapped captures described in Diablo's `reverse-engineering/native-captures/d2rloader-1.4.1-20261206/README.md`, pefile and keystone-engine 0.9.2. The raw captures remain external. Cosmetics can also be generated separately with `python tools/cosmetics_art.py --game $game --toolkit $coreToolkit` using D2R 3.4 build 95032.

```powershell
$mod = $PWD.Path
git -C $diablo apply --check "$mod/pd2rx/lightning-ui/shared-pages.patch"
if ($LASTEXITCODE) { throw 'Check the Diablo revision and patch state' }
git -C $diablo apply "$mod/pd2rx/lightning-ui/shared-pages.patch"
if ($LASTEXITCODE) { throw 'Patch failed' }
$homeDir = "$diablo/plugin-dev/compatibility-check"
$out = "$homeDir/builds/thin-$([guid]::NewGuid().ToString('N').Substring(0,8))"
python -B "$homeDir/experiments/pd2rx-shared-pages/build_candidate.py" --mod $mod --catalogue $catalogue --toolkit $coreToolkit --comp-toolkit $compToolkit --pyre $pyre --preview "$inputs/native_preview.h" --output $out
if ($LASTEXITCODE) { throw 'Build or navigation tests failed' }
python -B pd2rx/docs/lightning-ui/verify_corrections.py --plugins "$out/plugins" --candidate-output "$out/candidate.json"
```

CMake fetches the two SHA-256 pinned archives in Core's CMakeLists.txt. For offline use add `--archives <directory>` to build_candidate.py and supply those exact archives as `stormlib.zip` and `sqlite.zip`. A different compiler can change a DLL hash. Investigate any mismatch before qualifying new receipts. The build runs both Shared tests and never installs or starts a runtime.

### Standard release and upstream panel rebuilds

Keep upstream tools, their tests, the stock Cube and four controller inventory sprites unchanged.
The desktop Garden pause override and five authored sprites live in [masters](../../lightning-ui/masters).
The [manifest](../../lightning-ui/masters.json) pins both sides of each substitution. No master goes into files/data.

Run the normal release preparation steps, including Cosmetics, then run these commands from the checkout.

```powershell
python -B -m modkit build .
python -B tools/mirror_base_bank.py
python -B pd2rx/tools/lightning_ui/release.py
```

The last command requires a fresh out/data. It checks the six inputs, prepares the replacements, then verifies
108 standard Bronze sprites and five other overrides in the tree read by the packager. The Cube receives its
master before Bronze. Rebuild out/data before retrying a failed release. The optional candidate path checks
all 128 framed sprites, including the 20 Thin-only sprites. Run the regression checks with
`python -B -m unittest discover -s pd2rx/tests -p test_cinder_exteriors.py`.
