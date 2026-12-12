#!/bin/sh
# Rebuild Iskatu from the grafted body mesh to checked game files (see NOTES.md for the steps before: TripoSG body and
# head, ai_to_npz.py, headfit.py, graft_bl.py, islands.py).
#
#   BL=<blender 4.5> PY=<python with numpy scipy opencv PIL> TK=<d2rAI-toolkit> ASSETKIT_CONFIG=<assetkit.toml> \
#   W=<work dir holding rig.blend and the body npz> sh run_all.sh body.npz
#
# Writes into W: joints.json, master.blend, tex/, proj.npz, look3_*.png, anim1/ and anim1.png (clip sheet), out/ (export,
# stage, render, data). Then copy out/stage/overlay and out/data/global into files/data (docs/features/original-monsters.md).
set -e
S=$(cd "$(dirname "$0")" && pwd); M=$S/..
: "${BL:?}" "${PY:?}" "${TK:?}" "${ASSETKIT_CONFIG:?}" "${W:?}"
AB=$TK/assetkit/monster3d/blender/author_bl.py; O=$W/out
cd "$W"
"$PY" "$S/joints.py" joints.json
"$BL" -b rig.blend -noaudio --python "$S/build_ai_bl.py" -- "$W/joints.json" "$W/$1" "$W/master.blend" 2>&1 | grep -E "BUILD|Error"
"$BL" -b master.blend -noaudio --python "$S/tex_bl.py" -- "$W/joints.json" "$W/symbols.png" "$W/tex" 2>&1 | grep -E "TEX|Error" || true
"$BL" -b master.blend -noaudio --python "$S/proj_bl.py" -- "$S/views.json" "$W/proj.npz" 2>&1 | grep -E "PROJ|Error"
"$PY" "$S/glyphs.py" joints.json symbols.png
"$PY" "$S/proj.py" proj.npz "$S/views.json" tex/iskatu_albedo.png symbols.png tex/iskatu_albedo_proj.png tex/iskatu_mask.png
"$BL" -b master.blend -noaudio --python "$S/setalb_bl.py" -- "$W/tex/iskatu_albedo_proj.png" 2>&1 | grep -E "^albedo|Error"
"$BL" -b master.blend -noaudio --python-exit-code 1 --python "$S/anim_bl.py"
"$BL" -b master.blend -noaudio --python "$S/look_bl.py" -- "$W/look3" 2>&1 | grep -E "LOOK|Error"
rm -rf anim1; "$BL" -b master.blend -noaudio --python "$S/animsheet_bl.py" -- "$M/monster.json" "$W/anim1" 2>&1 | grep -E "SHEET|Error"
"$PY" "$S/sheet.py" "$M/monster.json" anim1 anim1.png 110
rm -rf "$O"; mkdir -p "$O"; cd "$TK"; export PYTHONPATH=.
"$BL" -b "$W/master.blend" -noaudio --python "$AB" -- export "$O/export" 2>&1 | tail -1
"$PY" -m assetkit.monster3d author hd --monster "$M/monster.json" "$O/export" "$O/stage" 2>&1 | tail -1
"$BL" -b "$W/master.blend" -noaudio --python "$AB" -- render "$M/monster.json" "$O/render" --ss 2 2>&1 | grep -cE "^render"
"$PY" -m assetkit.monster3d author legacy --monster "$M/monster.json" "$O/render" "$O/data" 2>&1 | tail -2
# Preserve the approved material and the original hover boxes for the animation remaster.
DATA=$M/../../../files/data
ORM=hd/character/enemy/pd2r_iskatu/iskatu_orm.texture
cp "$DATA/$ORM" "$O/stage/overlay/$ORM"
cp "$DATA/global/monsters/!8/cof/"*.cof "$O/data/global/monsters/!8/cof/"
"$PY" -m assetkit.monster3d author check --monster "$M/monster.json" "$O/stage" "$O/data" 2>&1 | tail -8
"$PY" -m assetkit.monster3d author sheet --monster "$M/monster.json" "$O/stage" "$O/data" "$O/sheet.png" --no-gate 2>&1 | tail -1
"$PY" -m assetkit.monster3d author manifest --monster "$M/monster.json" "$W/master.blend" "$O/export" "$O/stage" "$O/data" "$O/manifest.json" 2>&1 | tail -1
echo RUN_ALL done
