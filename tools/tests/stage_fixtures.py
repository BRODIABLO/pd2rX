"""Shared inputs and output inventory for the optional real 2.5D build tests."""

import os
from pathlib import Path

from data_tables import ROOT

import pd2_25d_stage as stage

LOCAL_INPUTS = ("PD2R_MXL", "PD2R_S14", "PD2R_D2R_EXTRACT")


def diablo_map_args(out):
    s14, d2r = Path(os.environ["PD2R_S14"]), Path(os.environ["PD2R_D2R_EXTRACT"])
    tiles = d2r / "data/global/tiles"
    dt1 = ("fort/plaza", "fort/interior", "fort/exterior", "fort/foregate", "mesa/floor", "mesa/inv_wall", "mesa/stairs")
    return [
        "build", "--mxl", os.environ["PD2R_MXL"],
        "--ds1", str(s14 / "extract/pd2maps/data/global/tiles/expansion/map/UberDiabloLvl.ds1"),
        *[arg for name in dt1 for arg in ("--dt1", f"act4/{name}.dt1={tiles / 'act4' / (name + '.dt1')}")],
        "--palette", str(d2r / "data/global/palette/act4/pal.dat"), "--act", "4", "--biome", "act4_fort",
        "--name", "pd2r25d/expansion/map/uberdiablolvl.ds1", "--excel", str(s14 / "data/global/excel"),
        "--d2r", str(d2r), "--lod-base", str(ROOT / "files/data/hd/model_lod_desc.bin"), "--out", str(out),
    ]


def output_hashes(root):
    return {p.relative_to(root).as_posix(): stage.sha(p) for p in sorted(root.rglob("*")) if p.is_file()}
