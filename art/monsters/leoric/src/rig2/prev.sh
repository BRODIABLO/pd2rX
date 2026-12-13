#!/bin/sh
# preview.sh <blend> <tag> <clip:mode:frames>... : export HD from the blend, render 3 facings at gameplay frames, make GIF + sheet
set -e
export ASSETKIT_CONFIG=${LEORIC_WORK:?}/assetkit.toml
B=$1; TAG=$2; shift 2
A=$LEORIC_WORK/rig2; P=$A/prev/$TAG; export TK=${TK:-../d2rAI-toolkit}
rm -rf $P; mkdir -p $P
cd $TK
${BLENDER:-blender} -b "$B" -noaudio --python-exit-code 1 --python assetkit/monster3d/blender/author_bl.py -- export $P/export > $P/export.log 2>&1
python -m assetkit.monster3d author hd --monster $LEORIC_WORK/monster.json $P/export $P/stage > $P/hd.log 2>&1
python $LEORIC_WORK/rig2/frames.py $P "$@"
