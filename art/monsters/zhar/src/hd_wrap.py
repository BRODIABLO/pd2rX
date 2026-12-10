"""author hd with a ClipWriter that borrows float-curve templates from another native file when the donor
(summoner) only has compressed curve types, and resets the donor scale curves on rewritten tracks. Usage: py -3 hd_wrap.py <author hd args...>"""
import os, sys, runpy
from pathlib import Path
from assetkit.formats import d2r_model as dm
from assetkit.monster3d import s5_death

KEYS = ("CurveDataHeader_DaK32fC32f", "CurveDataHeader_D4Constant32f", "CurveDataHeader_D3Constant32f")
FALLBACK = Path(os.environ.get("CURVE_SRC",
                os.path.join(os.environ["M3D_WORK"], "cache/casc/95032/hd/character/enemy/diablo/animation/combined.animations")))
_init = s5_death.ClipWriter.__init__


def _kinds(tree, out):
    for an in tree["Animations"]:
        for tg in an["TrackGroups"]:
            for tr in tg["TransformTracks"]:
                for k in ("OrientationCurve", "PositionCurve", "ScaleShearCurve"):
                    if tr.get(k):
                        v = tr[k]["CurveData"]
                        out.setdefault(list(v.obj.f)[0], v)
    return out


def init(self, tree):
    try:
        _init(self, tree)
        k = _kinds(tree, {})
    except SystemExit:
        k = _kinds(tree, {})
        k = _kinds(dm.parse_tree(dm.Gr2File.read(FALLBACK.read_bytes())), k)
        self.tmpl_k, self.tmpl_q, self.tmpl_p = (k[x] for x in KEYS)
        self.real = self.tmpl_k.obj["Knots"][0].td
        self.tmpl_c = k.get("CurveDataHeader_DaConstant32f")
        print("hd_wrap: float curve templates borrowed from", FALLBACK, file=sys.stderr)
    if "CurveDataHeader_DaIdentity" not in k:
        k = _kinds(dm.parse_tree(dm.Gr2File.read(FALLBACK.read_bytes())), k)
    self.tmpl_i = k["CurveDataHeader_DaIdentity"]


def identity(t):
    """A fresh DaIdentity curve (no shared objects with the donor tree)."""
    return dm.Variant(t.td, dm.Obj(t.obj.td, {n: (dm.Obj(v.td, dict(v.f)) if isinstance(v, dm.Obj) else v)
                                              for n, v in t.obj.f.items()}))


_set_track = s5_death.ClipWriter.set_track


def set_track(self, tr, qs, ps, ts):
    """set_track never cleared the donor's ScaleShearCurve, so summoner's scale keys (staff_M_JNT1 x111, wrist_R
    x0.009, sleeves up to x3.09) rode on our rewritten tracks (toolkit #634). Reset to identity; scale_track (the model
    fit) still multiplies on top afterwards."""
    _set_track(self, tr, qs, ps, ts)
    if tr.get("ScaleShearCurve") is not None:
        tr["ScaleShearCurve"]["CurveData"] = identity(self.tmpl_i)


s5_death.ClipWriter.__init__ = init
s5_death.ClipWriter.set_track = set_track
sys.argv = ["assetkit.monster3d"] + sys.argv[1:]
runpy.run_module("assetkit.monster3d", run_name="__main__")
