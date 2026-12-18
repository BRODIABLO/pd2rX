# Lightning UI Pass 6

This is an offline update over the corrected Pass 3 files. [Acceptance](ACCEPTANCE.csv) tracks 40 decisions. [Coverage](UI-COVERAGE.csv) records all 31 families and links their affected files. The cathedral and the proposed loading screen are excluded. [In-game checks](CHECKLIST.md) remain open.

## Inventory and Cosmetics

Core Rules disabled the tabs in the prior slot 3 run. Its log reported missing art and the installed data lacked the generated Cosmetics backdrop. In [tab.cpp](../../../../plugin/core-rules/cosmetics/tab.cpp), ArtInstalled checks the backdrop and Sync hides both button pairs and shows the fallback title when support is unavailable. The desktop background also contained a painted, oversized copy of the two buttons.

The expanded inventory now has clean stone behind the real widgets. Frame 0 is idle, 1 is hover and 2 is pressed or active. The labels, click messages and tab visibility still belong to the existing layouts and Core Rules. The inventory swap sheets retain the opposite native frame orders on desktop and controller. The local charm tint carries the upright Gothic arches. Its 40 interiors exclude the sample grid and preserve the original neutral taupe at every shared rail. Neither outer ornament returns.

The offline candidate includes the matching local set of 89 generated Cosmetics files, including locked previews and legacy companions. Their filenames are derived from the options table. They are ignored by Git as required by the repository. A clean local installation needs the normal [Cosmetics art generator](../../../../tools/cosmetics_art.py) or matching release outputs. The dedicated Lightning tab alias remains independent of the generator's stock underline. The candidate verifier checks the real backdrop, previews, both click routes and hover frames before writing a candidate list. No plugin or persistence changes were needed.

## Native outputs

- [Resources](resources.csv) lists 256 standard sprites, one controller Quest layout, 84 optional Thin sprites and the 89 generated prerequisites. The original 40-byte sprite headers are preserved. [Sources](sources.json) pins the package and donors.
- [Controls](buttons.json) records the state consumers. The shared renderer isolates the selected cinder branches from the reference, with a continuous engraved C border on tabs. It preserves normal, locked and independent focus artwork. Only actual selected or pressed states receive their assigned treatment.
- [Skills, Quest and Waypoints](skills.json) records the restored Chaos corner and instruction frame. The controller description starts at y992 instead of y1020, retaining the full 1442 by 378 box. This clears the frame at y1386 by 16 pixels. Live title, description and navigation messages are unchanged.
- [Stash](stash.json) records the two banks and Thin aliases. The stone under the eight main tabs remains clear, including both sides of the Maps tier buttons. All 2,976 card variants stay intact. Vendor categories, Maps tiers and Set selectors have the extra-thin C edge.

## Reproduction

Use Python with Pillow and NumPy. Set LIGHTNING_R6 to the unpacked correction directory. Supply a separate frozen corrected Pass 3 tree to the four compilers. Their outputs are deltas and must be applied over that tree. Use the original optional Thin input manifest for the stash pass. The reference bundle and local verification dependencies are external inputs.

~~~powershell
$work = 'C:\Workspaces\Diablo'
$session = Join-Path $work 'scratch\20261216-ui-pass6'
$env:LIGHTNING_R6 = Join-Path $session 'pd2rX-UI-Revamp-Corrections'
$env:LIGHTNING_R2 = $env:LIGHTNING_R6
$env:PYTHONPATH = Join-Path $work 'scratch\20261216-lightning-ui\lib'
$tools = 'pd2rx/tools/lightning_ui'
foreach ($name in 'inventory','skills','buttons','stash') {
    $args6 = @('--before', "$session\before", '--out', "$session\repeat")
    if ($name -eq 'stash') {
        $args6 += @('--base', "$work\scratch\20261216-lightning-ui\thin-manifest.json")
    }
    python -B "$tools/$($name)_r6.py" @args6
    if ($LASTEXITCODE -ne 0) { throw "$name failed" }
}
python -B pd2rx/docs/lightning-ui/verify_corrections.py --diablo $work --before-pass3 "$session\before"
~~~

The optional --candidate-output flag accepts a fresh filename. The combined check resolves 3,984 unique offline destinations, preserving the two Thin layout overrides. Older launcher lists omit the Cosmetics prerequisites. This workflow never launches the game.
