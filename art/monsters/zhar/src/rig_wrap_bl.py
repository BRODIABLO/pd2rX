# Runs the toolkit's rig_bl.py with rigfit.classify patched for summoner: its thigh roots hip_L/R_JNT carry the trunk
# word "hip", so classify makes them two extra axial chains (axial_C_0/_1 beside the spine axial_C_2) and rig_bl fails
# looking for "axial_C"; here each hip chain becomes the root of its leg chain and the spine is axial_C again.
# General for donors whose hip joints sit beside the pelvis (toolkit fix owed; reported to the orchestrator).
# Also leaves rig_ignore bones unweighted (a jaw stayed weighted), and measures the global map without a held staff taller than the body (Zhar only: refine/sets.json figure_verts).
# blender -b rig/rig.blend -P rig_wrap_bl.py -- <rig_bl.py args...>
import os
import sys
from pathlib import Path
TK = Path(os.path.join(os.environ["PYTHONPATH"], "assetkit/monster3d/blender/rig_bl.py"))
src = TK.read_text(encoding="utf-8")
head, tail = src.rsplit("\nmain()", 1)
assert tail.strip() == "", "rig_bl.py no longer ends with main()"
ns = {"__file__": str(TK), "__name__": "rig_bl"}
exec(compile(head, str(TK), "exec"), ns)
rigfit = ns["rigfit"]
_classify = rigfit.classify


def classify(rig):
    c = _classify(rig)
    ign = {w.lower() for w in rig.get("ignore", ())}   # rig_ignore keeps a mouth extra weighted (classify's
    for n, b in c["bones"].items():                     # WEIGHTED_EXTRA test): leave ignored bones unweighted
        if ign & set(rigfit.words(n)):
            b["weighted"] = False
    chains = {ch["id"]: ch for ch in c["chains"]}
    axial = [ch for ch in c["chains"] if ch["role"] == "axial"]
    if "axial_C" in chains or len(axial) < 2:
        return c
    spine = max(axial, key=lambda ch: len(ch["bones"]))
    rename = {spine["id"]: "axial_C"}
    for ch in axial:
        if ch is spine:
            continue
        side = "L" if "_L_" in ch["root"] or ch["root"].endswith("_L") else "R"
        leg = chains["leg_" + side]
        leg["bones"] = ch["bones"] + leg["bones"]; leg["root"] = ch["root"]
        rename[ch["id"]] = leg["id"]
        for n in ch["bones"]:
            c["bones"][n]["role"] = "leg"
    spine["id"] = "axial_C"
    c["chains"] = sorted([ch for ch in c["chains"] if ch["role"] != "axial" or ch is spine], key=lambda ch: ch["id"])
    for b in c["bones"].values():
        b["chain"] = rename.get(b["chain"], b["chain"]); b["follows"] = rename.get(b["follows"], b["follows"])
    print("RIGWRAP", rename)
    return c


rigfit.classify = classify
# the global map scales the donor to the mesh's full height; Zhar's staff (1.15x his height) is not his body: measure
# the figure without the staff set's vertices (refine/sets.json, verts after body + head)
import json, numpy as np
sets = json.loads(Path(os.path.join(os.environ["ZHAR_RUN"], "refine/sets.json")).read_text())
_gmap = rigfit._global_map
NFIG = int(sets.get("figure_verts", 0))


def _global_map(rig, c, V):
    V = np.asarray(V)
    return _gmap(rig, c, V[:NFIG] if NFIG and len(V) == sets["verts"] else V)


rigfit._global_map = _global_map
ns["main"]()
