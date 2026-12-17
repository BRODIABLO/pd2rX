# Moonrise character selection

All five HD character-select events use the same cathedral camera and character position.
The game still selects the character's actual act. This change affects only the menu.
It changes no save data, gameplay tables, character classes, plugins or networking.

## How selection works

The shared preset is `files/data/hd/env/preset/ui/frontendact2.json`. Its name is historical.
The game uses different coordinates in this preset to display the individual act backgrounds.
Moonrise occupies the original Act I location.

In `files/data/global/ui/layouts/mainmenupanelhd.json`, keep the five camera and player pairs.
Each pair listens to its own `CharacterSelect:SelectAct:ActN` message. Only Act I's camera
activates on open. The remaining cameras use the same position, bounds, lighting profile and
42-degree vertical field of view. The five movers all use position [36, 0.5, 483] and yaw 75°.
If framing changes, update the five profiles together and realign the animation strips.

The layout and preset stay registered in `pd2rx/customizations/character-selection-ui.toml`.
The other 15 runtime files are registered in `pd2rx/customizations/moonrise.toml`.

## Editing the art

The editable sources live in `pd2rx/art/character-selection/moonrise/`.

- `reference.png` is the supplied cathedral artwork. `Moonrise.blend` contains the packed
  artwork, camera and continuous relief surface. The depth guide is `depth.npy`.
  `surface.json` stores local XYZ and UV coordinates plus indexed triangles.
- `Belfry.blend` and `Clouds.blend` contain the bell and mist animations. The menu plays the
  mist at two speeds. The stairs, trees and cathedral stay still.
- `shaders/` holds the HFX source for the rear lights. The root starts the emitter.
  Its glass layer animates the light intensity over six seconds. Keep the scene effect
  between the character and the backdrop so the character hides the light.
- The door and first window have their own 84-frame strips at 14 fps. These are menu
  overlays and have no depth test. Keep them clear of the character. Never add the rear
  windows back as menu overlays.

The game reads the exported assets in `files/data/`. The Blender scene does not preview
the game's final lighting, fog, animation strips or selected character.

## Rebuilding the lighting textures

Use Node.js and FFmpeg from the repository root in PowerShell. These commands write to
a new temporary directory and use the checked-in albedo as the texture header template.

```powershell
$root = (Get-Location).Path
$dest = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid().ToString()))
$scriptsDir = Join-Path $root 'pd2rx/tools/moonrise'
$sourceDir = Join-Path $root 'pd2rx/art/character-selection/moonrise'
$base = Join-Path $root 'files/data'
$texture = Join-Path $base 'hd/env/texture/global/ui/px_chapel_alb.texture'
Push-Location $dest.FullName
try {
    New-Item -ItemType Directory -Path 'data/global/ui/layouts','data/hd/global/ui/px_cathedral' -Force
    Copy-Item "$base/global/ui/layouts/mainmenupanelhd.json" 'data/global/ui/layouts/'
    node "$scriptsDir/firelight.mjs" .
    node "$scriptsDir/glass-mask.mjs"
    node "$scriptsDir/transcode.mjs" ffmpeg "$sourceDir/reference.png" $texture px_chapel_alb.texture
} finally {
    Pop-Location
}
$dest.FullName
```

Compare the generated standard and low-end `threshold` and `west` sprites with
`files/data/hd/global/ui/px_cathedral/`. Compare `glass.texture` and `unit.texture` with
`files/data/hd/vfx/textures/px_moonrise/`. Check the albedo against the header template.
These commands rebuild seven assets. The mesh, packed material, particle graph, bell and
mist require their respective authoring tools.

## Verification

Run `python -B -m unittest discover -s pd2rx/tests -p test_moonrise.py` and
`python -B pd2rx/tools/check_customizations.py`. To review the large preset change,
use `git diff --histogram origin/main -- files/data/hd/env/preset/ui/frontendact2.json`.

For a live check, use an authorized isolated slot. Open the menu, switch between
characters saved in Acts I through V, then return to the first character. Check framing,
lighting, the selection marker and difficulty selection. Watch at least two six-second
cycles with the Warlock and Sorceress. Equipment and hands should hide the rear lights.

The development preview was checked with all eight classes at 1280 × 720.

## Texture headers

Byte 7 of a `.texture` header is the mip count, and it must equal the u32 at offset 0x1C.
D2R sizes the GPU texture from byte 7 and reads one mip-table entry per level. An earlier
build copied byte 7 from a template, so `glass.texture` declared 10 mips but carried 9.
The menu then uploaded a mip past the file's data and crashed with access violation
0xC0000005 at D2R + 0x12D3786 inside `UploadTextureSubresourceInBands`. The crash appeared
on returning to character select and once at 4K startup. Both generators now write
byte 7, and `test_moonrise.py` checks every Moonrise texture header.
