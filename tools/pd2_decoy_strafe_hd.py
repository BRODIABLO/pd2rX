"""Rebuild Decoy's draw and release banks from the pinned D2R extraction.

    py -3 tools/pd2_decoy_strafe_hd.py --d2r <extracted data directory>

Uses the pinned toolkit's AssetKit animation writer. Install the AssetKit dependencies
before running this script. Generate the bindings with pd2_sequence_states_hd.py.
"""

import argparse
import csv
import sys
from pathlib import Path

import pd2_table
from pd2_sequence_states_hd import DECOY_STRAFE_ANIMATION, DECOY_STRAFE_CLIP, DECOY_STRAFE_STAGES, ROOT

SOURCE_FPS = 60
SAMPLE_FPS = 200
NAVI = Path("hd/character/npc/navi/animation")

# Source frame before the snap and the measured release, for matching body and bow motion.
SOURCES = {
    DECOY_STRAFE_CLIP: (NAVI, "attack1", 21, 23.5),
    "long_bow": (NAVI / "weapon", "attack1_long_bow", 21, 24.5),
    "short_battle_bow": (NAVI / "weapon", "attack1_short_battle_bow", 15, 17.5),
}


def validate_sequence(table: Path) -> None:
    with table.open(encoding="utf-8-sig", newline="") as stream:
        rows = [row for row in csv.DictReader(stream, delimiter="\t") if row["sequence"] == "seq_dopplestrafe"]
    steps = tuple(i for i, row in enumerate(rows) if row["event"] == "2")
    if len(rows) != 12 or steps != (2, 6):
        raise ValueError(f"Decoy SQ schedule changed: {len(rows)} steps, releases {steps}")


def phase_timing(step: int, peak: float, release: float, end: float):
    # Finish each draw just before the donor's string snap. The client event advances the phase,
    # so a mid-burst chill can lengthen the held draw without releasing early.
    peak /= SOURCE_FPS
    held = (release - 0.7) / SOURCE_FPS
    released = (release + 0.9) / SOURCE_FPS
    if step == 0:
        return (0, .082, .115, .155), (0, peak, held, held)
    if step == 2:
        return (0, .014, .047, .052, .106, .131, .155), (held, released, end, 0, peak, held, held)
    return (0, .014, .068, .142), (held, released, (released + end) / 2, end)


def write_banks(d2r: Path, out: Path) -> None:
    toolkit = pd2_table.toolkit(ROOT)
    sys.path.insert(0, str(toolkit))
    import numpy as np
    from assetkit.formats import d2r_mesh
    from assetkit.monster3d.s5_death import ClipWriter
    from assetkit.view import gr2

    def retime(wrapper, dimension, times, source_times, quaternion=False):
        curve = gr2.curves.decode(wrapper, dimension)
        if curve.controls is None or len(curve.controls) < 2:
            return
        values = np.array([gr2.sample_curve(curve, t, dimension) for t in source_times])
        if np.allclose(values, values[0], rtol=0, atol=1e-7):
            return
        if quaternion:
            for i in range(1, len(values)):
                if values[i - 1] @ values[i] < 0:
                    values[i] *= -1
        wrapper["CurveData"] = writer.curve_k(times, values.ravel())

    _, donor = gr2.load_tree((d2r / NAVI / "combined.animations").read_bytes())
    writer = ClipWriter(donor)
    for name, (folder, stock_name, peak, release) in SOURCES.items():
        source_bank = (d2r / folder / "combined.animations").read_bytes()
        clips = []
        for phase, step in DECOY_STRAFE_STAGES:
            model, tree = gr2.load_tree(source_bank)
            clip = next(a for a in tree["Animations"] if a["Name"] == stock_name)
            authored, source = phase_timing(step, peak, release, clip["Duration"])
            times = np.arange(round(authored[-1] * SAMPLE_FPS) + 1) / SAMPLE_FPS
            source_times = np.interp(times, authored, source)
            for group in clip["TrackGroups"]:
                for track in group["TransformTracks"]:
                    retime(track["OrientationCurve"], 4, times, source_times, quaternion=True)
                    retime(track["PositionCurve"], 3, times, source_times)
                    retime(track["ScaleShearCurve"], 9, times, source_times)
                for track in group["VectorTracks"]:
                    retime(track["ValueCurve"], track["Dimension"], times, source_times)
            clip["Name"] = f"{name}_{phase}"
            clip["Duration"] = float(times[-1])
            clip["TimeStep"] = 1 / SAMPLE_FPS
            clips.append(clip)
        tree["Animations"] = clips
        tree["TrackGroups"] = [group for clip in clips for group in clip["TrackGroups"]]
        tree["FromFileName"] = DECOY_STRAFE_CLIP
        bank = DECOY_STRAFE_ANIMATION if name == DECOY_STRAFE_CLIP else DECOY_STRAFE_ANIMATION / name
        target = out / bank / "combined.animations"
        d2r_mesh.write_model(model, tree, target)
        print(f"wrote {target}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--d2r", default=pd2_table.D2R_DATA, type=Path)
    parser.add_argument("--out", default=ROOT / "files" / "data", type=Path)
    args = parser.parse_args()
    validate_sequence(ROOT / "files" / "data" / "global" / "excel" / "monseq.txt")
    write_banks(args.d2r, args.out)


if __name__ == "__main__":
    main()
