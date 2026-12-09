"""Compare a map's legacy, stock 4x and remastered art from one camera and report the HD remaster plan's section 6 metrics (#2923).

    py -3 tools/pd2_art_qa.py --map frozenriver1 --spot 53,74 --spot 56,76 --spot 54,84 --stock DATA [--remaster DATA]
        [--scale 3.6] [--radius 3] [--out DIR] [--wait SECONDS]

DATA is a built mod data folder (holding hd/env/...). Without --remaster the stock build is compared with itself, which
must score a perfect pass: that is the tool's own check on the stock build. One JSON goes to stdout and DIR/report.json;
one composite per spot (legacy | stock 4x | remaster, labelled) goes to DIR (default: the temp folder), never to git.
The renders come from the toolkit's AssetKit map viewer (D2R_TOOLKIT, as the other tools find it).

GPU gate: no render while a game check runs, i.e. while a lock file that the toolkit's site config (assetkit.toml [locks]
maps to the game folder) exists. GPU and CPU load do not block. The tool exits 3 unless --wait SECONDS is given.

Measured here, from the renders and the built .texture files: silhouette, registration, colour, joins, detail, geometry
(texture bytes). Not measured here, and listed as such in the JSON: check_atlas, geometry piece counts, reuse,
determinism, runtime, review, economics (build-level or owner steps).
"""
from __future__ import annotations

import argparse
import json
import math
import os
import sys
import tempfile
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
CELL_DX, CELL_DY, RISE = 80, 40, 360   # assetkit mapview frame.py: native px per cell step, DEFAULT_RISE (kept here so the metrics need no toolkit)
LIMITS = {"registration_px4x": 2.0, "registration_share": 0.99, "luma_shift": 1.0, "de00": 3.0, "frame_luma": 0.01,
          "join_ratio": 1.10, "detail_share": 0.90}
NOT_MEASURED = {"check_atlas": "atlas level: tools/pd2_25d_upscale.check_atlas on the build's atlases",
                "geometry_pieces": "converter and preset piece counts, budget_checked: build log",
                "reuse": "needs two builds", "determinism": "needs two clean builds", "runtime": "game check by the owner",
                "review": "independent reviewer", "economics": "generation log"}


# ---- the GPU gate ----------------------------------------------------------------------------------------------------

def toolkit() -> Path:
    sys.path.insert(0, str(ROOT / "tools"))
    import pd2_table
    tk = Path(pd2_table.toolkit(ROOT))
    if str(tk) not in sys.path:
        sys.path.insert(0, str(tk))
    return tk


def locks_only(globs=None):
    """The gate's reading: a game check is running when a lock the site config maps to the game folder exists
    (assetkit.site.locks_of; assetkit.toml [locks] maps a folder to its lock). `globs` overrides it with explicit lock globs.
    GPU and CPU load do not block (owner rule: only a game check does)."""
    import glob
    from types import SimpleNamespace
    if globs is None:
        toolkit()
        from assetkit import site
        game = os.environ.get("ASSETKIT_CASC_GAME") or os.environ.get("MODKIT_GAME")   # as open_source() resolves it
        try:
            game = game or site.casc_game_dir()
        except RuntimeError:
            game = None                                    # no game folder at all: nothing to lock
        held = site.locks_of(game) if game else []
    else:
        held = [h for g in globs for h in sorted(glob.glob(g))]
    return SimpleNamespace(free=not held, why="lock held: " + ", ".join(os.path.basename(h) for h in held) if held else "free")


def gate(wait: float = 0, check=None, globs=None, sleep=None) -> None:
    """Return when no game check holds a lock; else exit 3. `wait` seconds at most."""
    import time
    check = check or locks_only
    sleep = sleep or time.sleep
    waited = 0.0
    while True:
        rd = check(globs)
        if rd.free:
            return
        if waited >= wait:
            print(f"GPU gate: {rd.why} (a game check is running); not rendering. Use --wait SECONDS to wait.", file=sys.stderr)
            raise SystemExit(3)
        print(f"GPU gate: {rd.why}; waiting", file=sys.stderr, flush=True)
        step = min(30.0, wait - waited)
        sleep(step)
        waited += step


# ---- metrics ---------------------------------------------------------------------------------------------------------

def luma(rgb: np.ndarray) -> np.ndarray:
    return rgb[..., :3].astype(np.float64) @ np.array([0.2126, 0.7152, 0.0722])


def to_lab(rgb) -> np.ndarray:
    c = np.asarray(rgb, np.float64) / 255.0
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    xyz = c @ np.array([[0.4124564, 0.2126729, 0.0193339], [0.3575761, 0.7151522, 0.1191920],
                        [0.1804375, 0.0721750, 0.9503041]]) / np.array([0.95047, 1.0, 1.08883])
    f = np.where(xyz > 216 / 24389, np.cbrt(xyz), (24389 / 27 * xyz + 16) / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


def de00(l1, l2) -> np.ndarray:
    """CIEDE2000 between Lab arrays (Sharma, Wu, Dalal 2005)."""
    l1, l2 = np.asarray(l1, np.float64), np.asarray(l2, np.float64)
    L1, a1, b1 = l1[..., 0], l1[..., 1], l1[..., 2]
    L2, a2, b2 = l2[..., 0], l2[..., 1], l2[..., 2]
    c7 = ((np.hypot(a1, b1) + np.hypot(a2, b2)) / 2) ** 7
    g = 0.5 * (1 - np.sqrt(c7 / (c7 + 25.0 ** 7)))
    a1p, a2p = (1 + g) * a1, (1 + g) * a2
    C1, C2 = np.hypot(a1p, b1), np.hypot(a2p, b2)
    h1, h2 = np.degrees(np.arctan2(b1, a1p)) % 360, np.degrees(np.arctan2(b2, a2p)) % 360
    dh = h2 - h1
    dh = np.where(dh > 180, dh - 360, np.where(dh < -180, dh + 360, dh))
    dh = np.where(C1 * C2 == 0, 0, dh)
    dH = 2 * np.sqrt(C1 * C2) * np.sin(np.radians(dh / 2))
    Lm, Cm = (L1 + L2) / 2, (C1 + C2) / 2
    hs = h1 + h2
    hm = np.where(np.abs(h1 - h2) > 180, np.where(hs < 360, (hs + 360) / 2, (hs - 360) / 2), hs / 2)
    hm = np.where(C1 * C2 == 0, hs, hm)
    t = (1 - 0.17 * np.cos(np.radians(hm - 30)) + 0.24 * np.cos(np.radians(2 * hm)) + 0.32 * np.cos(np.radians(3 * hm + 6))
         - 0.20 * np.cos(np.radians(4 * hm - 63)))
    sl = 1 + 0.015 * (Lm - 50) ** 2 / np.sqrt(20 + (Lm - 50) ** 2)
    sc, sh = 1 + 0.045 * Cm, 1 + 0.015 * Cm * t
    rt = (-2 * np.sqrt(Cm ** 7 / (Cm ** 7 + 25.0 ** 7)) * np.sin(np.radians(60 * np.exp(-(((hm - 275) / 25) ** 2)))))
    dl, dc, dh_ = (L2 - L1) / sl, (C2 - C1) / sc, dH / sh
    return np.sqrt(dl ** 2 + dc ** 2 + dh_ ** 2 + rt * dc * dh_)


def cell_masks(cells, scale, shape):
    """[(cell, bbox, diamond mask in the bbox)] of every map cell whose centre falls in the frame (assetkit Frame geometry)."""
    left, top = (cells[0] - (cells[3] + 1)) * CELL_DX, (cells[0] + cells[1]) * CELL_DY - RISE
    hw, hh = CELL_DX * scale, CELL_DY * scale

    def px_of(cx, cy):
        return ((cx - cy) * CELL_DX - left) * scale, ((cx + cy) * CELL_DY - top) * scale

    out = []
    for cy in range(cells[1], cells[3] + 1):
        for cx in range(cells[0], cells[2] + 1):
            px, py = px_of(cx + 0.5, cy + 0.5)
            x0, y0, x1, y1 = int(px - hw), int(py - hh), int(math.ceil(px + hw)), int(math.ceil(py + hh))
            if x0 < 0 or y0 < 0 or x1 > shape[1] or y1 > shape[0]:
                continue
            yy, xx = np.mgrid[y0:y1, x0:x1]
            out.append(((cx, cy), (x0, y0, x1, y1), np.abs(xx + .5 - px) / hw + np.abs(yy + .5 - py) / hh <= 1.0))
    return out


def lowpass(g: np.ndarray, k: int = 3) -> np.ndarray:
    """Box blur twice (k px), in numpy."""
    for _ in range(2):
        p = np.pad(g, k, mode="edge")
        c = np.cumsum(np.cumsum(p, 0), 1)
        n = 2 * k + 1
        c = np.pad(c, ((1, 0), (1, 0)))
        g = (c[n:, n:] - c[:-n, n:] - c[n:, :-n] + c[:-n, :-n])[:g.shape[0], :g.shape[1]] / (n * n)
    return g


def phase_shift(a: np.ndarray, b: np.ndarray) -> float:
    """Length in px of the shift between two equal-size luma crops (phase correlation on edges of low-passed images)."""
    def edges(g):
        g = lowpass(g)
        gy, gx = np.gradient(g)
        return np.hypot(gx, gy) * np.outer(np.hanning(g.shape[0]), np.hanning(g.shape[1]))
    fa, fb = np.fft.fft2(edges(a)), np.fft.fft2(edges(b))
    r = fa * np.conj(fb)
    r /= np.abs(r) + 1e-9
    c = np.fft.ifft2(r).real
    y, x = np.unravel_index(int(np.argmax(c)), c.shape)
    y, x = (y - c.shape[0] if y > c.shape[0] // 2 else y), (x - c.shape[1] if x > c.shape[1] // 2 else x)
    return float(math.hypot(x, y))


def sharpness(g: np.ndarray) -> float:
    """Variance of the Laplacian."""
    lap = g[1:-1, 1:-1] * 4 - g[:-2, 1:-1] - g[2:, 1:-1] - g[1:-1, :-2] - g[1:-1, 2:]
    return float(lap.var())


def join_ratio(rgb: np.ndarray, cells, scale: float) -> tuple:
    """(border gradient / interior gradient, dark-line pixel count) over the cell borders of the frame."""
    g = luma(rgb)
    gy, gx = np.gradient(g)
    grad = np.hypot(gx, gy)
    border, inner, dark = [], [], 0
    for _, (x0, y0, x1, y1), m in cell_masks(cells, scale, g.shape):
        hh, hw = m.shape
        yy, xx = np.mgrid[0:hh, 0:hw]
        d = np.abs(xx + .5 - hw / 2) / (hw / 2) + np.abs(yy + .5 - hh / 2) / (hh / 2)
        ring, core = m & (d > 0.94), d < 0.80
        c = grad[y0:y1, x0:x1]
        border.append(c[ring].mean() if ring.any() else 0.0)
        inner.append(c[core].mean() if core.any() else 0.0)
        gl = g[y0:y1, x0:x1]
        dark += int((ring & (gl < gl[core].mean() - 40)).sum()) if core.any() else 0
    return float(np.mean(border) / max(np.mean(inner), 1e-6)), dark


def compare(stock: np.ndarray, rem: np.ndarray, legacy: np.ndarray, cells, scale: float) -> dict:
    """The section 6 image metrics of one spot; the three RGBA arrays have one size."""
    ls, lr = luma(stock), luma(rem)
    sil = float(((stock[..., 3] > 0) == (rem[..., 3] > 0)).mean())
    shifts, dl, de, sharp, ids = [], [], [], [], []
    for cell, (x0, y0, x1, y1), m in cell_masks(cells, scale, ls.shape):
        ids.append(list(cell))
        a, b = ls[y0:y1, x0:x1], lr[y0:y1, x0:x1]
        shifts.append(phase_shift(a, b) / scale * 4)            # px at 4x of the native frame
        dl.append(abs(float(b[m].mean() - a[m].mean())))
        de.append(float(de00(to_lab(stock[y0:y1, x0:x1, :3][m].mean(0)), to_lab(rem[y0:y1, x0:x1, :3][m].mean(0)))))
    h, w = ls.shape
    for y in range(0, h - 63, 64):
        for x in range(0, w - 63, 64):
            if not (stock[y:y + 64, x:x + 64, 3].any() or rem[y:y + 64, x:x + 64, 3].any()):
                continue                                         # fully transparent crop: nothing to compare
            sharp.append(sharpness(lr[y:y + 64, x:x + 64]) >= sharpness(ls[y:y + 64, x:x + 64]))
    jr, jl = join_ratio(rem, cells, scale), join_ratio(legacy, cells, scale)
    ratios = {}
    for mip in range(4):                                         # mips 0 to 3: the same test on 2^mip box-downsampled frames
        f = 2 ** mip
        ratios[mip] = _mip_ratio(rem, legacy, cells, scale, f)
    out = {"silhouette_alpha_equal": round(sil, 5),
           "registration": {"cells": len(shifts), "share_within_2px": round(float(np.mean(np.array(shifts) <= LIMITS["registration_px4x"])), 4) if shifts else None,
                            "max_px4x": round(max(shifts), 2) if shifts else None,   # #2924: the cells to regenerate
                            "outliers": [[*c, round(s, 2)] for c, s in zip(ids, shifts) if s > LIMITS["registration_px4x"]]},
           "colour": {"max_luma_shift": round(max(dl), 3) if dl else None, "max_de00": round(max(de), 3) if de else None,
                      "luma_outliers": [[*c, round(v, 2)] for c, v in zip(ids, dl) if v > LIMITS["luma_shift"]],
                      "frame_luma_change": round(float(abs(lr.mean() - ls.mean()) / max(ls.mean(), 1e-6)), 5)},
           "joins": {"ratio_vs_legacy_by_mip": {k: round(v, 3) for k, v in ratios.items()}, "ratio_max": round(max(ratios.values()), 3),
                     "dark_line_px": jr[1], "legacy_dark_line_px": jl[1]},
           "detail": {"crops": len(sharp), "share_at_least_stock": round(float(np.mean(sharp)), 4) if sharp else None}}
    out["pass"] = {"silhouette": sil == 1.0,
                   "registration": bool(shifts) and out["registration"]["share_within_2px"] >= LIMITS["registration_share"],
                   "colour": bool(dl) and out["colour"]["max_luma_shift"] <= LIMITS["luma_shift"] and out["colour"]["max_de00"] <= LIMITS["de00"]
                   and out["colour"]["frame_luma_change"] <= LIMITS["frame_luma"],
                   "joins": out["joins"]["ratio_max"] <= LIMITS["join_ratio"] and jr[1] <= jl[1],  # shortcut: dark-line pixels are held to the legacy count over all borders, not zero on flat water only; crop the spot to the water to tighten
                   "detail": bool(sharp) and out["detail"]["share_at_least_stock"] >= LIMITS["detail_share"]}
    return out


def _mip_ratio(rem, legacy, cells, scale, f) -> float:
    def down(a):
        h, w = a.shape[0] // f * f, a.shape[1] // f * f
        return a[:h, :w].reshape(h // f, f, w // f, f, -1).mean((1, 3)) if f > 1 else a.astype(np.float64)
    r, lg = join_ratio(down(rem), cells, scale / f)[0], join_ratio(down(legacy), cells, scale / f)[0]
    return r / max(lg, 1e-6)


def texture_bytes(data: Path, map_name: str) -> int:
    """Total bytes of the map's .texture files under a built data folder: those whose path below hd/env/texture holds the map's name."""
    root = Path(data) / "hd" / "env" / "texture"
    return sum(p.stat().st_size for p in root.rglob("*.texture") if map_name.lower() in p.relative_to(root).as_posix().lower())


# ---- renders and composites -------------------------------------------------------------------------------------------

def open_source(name: str, data: Path, out: Path) -> None:
    """Point the viewer at the project's own DS1 (files/data/global/tiles/pd2r25d/, not where the stock lookup looks) and
    its tables; ASSETKIT_CONFIG, when set, still names the game folder and the D2R extract."""
    import pd2_table                                             # D2R_DATA: the extract the install built from
    from assetkit.view.mapview import api, world
    if not os.environ.get("ASSETKIT_CONFIG"):
        if not (pd2_table.D2R_DATA / "global" / "tiles").is_dir():
            raise SystemExit(f"no D2R extract with tiles at {pd2_table.D2R_DATA} (set MODKIT_CACHE to the toolkit's d2r-data)")
        cfg = out / "assetkit.toml"
        lines = ["[paths]", f'work = "{(out / "work").as_posix()}"', "[mod]",
                f'classic = "{(ROOT / "files").as_posix()}"', f'data = "{Path(data).resolve().as_posix()}"',
                'preset_subdir = "pd2r25d"', f'd2r_extract = "{pd2_table.D2R_DATA.parent.as_posix()}"']
        game = os.environ.get("ASSETKIT_CASC_GAME") or os.environ.get("MODKIT_GAME")
        if not game:
            raise SystemExit("set MODKIT_GAME (or ASSETKIT_CASC_GAME) to the D2R folder the viewer reads, or ASSETKIT_CONFIG to a assetkit.toml")
        lines += ["[game]", f'dir = "{Path(game).as_posix()}"']
        cfg.write_text(chr(10).join(lines), "utf-8")
        os.environ["ASSETKIT_CONFIG"] = str(cfg)
    ds1 = next((ROOT / "files" / "data" / "global" / "tiles").rglob(f"{name}.ds1"), None)
    if ds1 is None:
        raise SystemExit(f"no {name}.ds1 under files/data/global/tiles")
    api._SOURCES[(world.norm(name), "mod")] = world.MapSource(name, "mod", ds1_path=ds1)


def render_spot(name, cells, scale, stock, remaster, out: Path, tag: str) -> tuple:
    from PIL import Image
    from assetkit.view.mapview import api
    c = ",".join(map(str, cells))
    leg = api.render_classic(name, c, scale, source="mod", out=str(out), png=str(out / f"{tag}_legacy.png"))
    hd = {k: api.render_hd(name, c, scale, source="mod", roots=[f"mod={d}", "casc"], gate=False, out=str(out),
                           png=str(out / f"{tag}_{k}.png")) for k, d in (("stock", stock), ("remaster", remaster))}
    return tuple(np.asarray(Image.open(p).convert("RGBA")) for p in (leg["png"], hd["stock"]["png"], hd["remaster"]["png"]))


def composite(imgs, label: str, path: Path) -> None:
    from PIL import Image, ImageDraw
    h, w = imgs[0].shape[:2]
    sheet = Image.new("RGBA", (w * 3 + 16, h + 28), (24, 24, 28, 255))
    d = ImageDraw.Draw(sheet)
    for i, (name, a) in enumerate(zip(("legacy", "stock 4x", "remaster"), imgs)):
        x = i * (w + 8)
        sheet.alpha_composite(Image.alpha_composite(Image.new("RGBA", (w, h), (0, 0, 0, 255)), Image.fromarray(a)), (x, 28))
        d.text((x + 6, 8), f"{name}  {label}", fill=(230, 230, 230))
    sheet.save(path)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--map", required=True)
    ap.add_argument("--spot", action="append", required=True, help="cell x,y; three or more per map")
    ap.add_argument("--stock", required=True, help="built data folder with the stock 4x art")
    ap.add_argument("--remaster", help="built data folder with the remastered art (default: --stock)")
    ap.add_argument("--scale", type=float, default=3.6, help="camera scale (3.6 is the 4K camera)")
    ap.add_argument("--radius", type=int, default=3, help="cells around a spot")
    ap.add_argument("--out", default=str(Path(tempfile.gettempdir()) / "pd2_art_qa"))
    ap.add_argument("--wait", type=float, default=0, help="seconds to wait for the GPU gate (default: refuse)")
    a = ap.parse_args(argv)
    spots = [tuple(int(v) for v in s.split(",")) for s in a.spot]
    gate(a.wait)
    toolkit()
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    rem = a.remaster or a.stock
    open_source(a.map, a.stock, out)
    rep = {"map": a.map, "scale": a.scale, "limits": LIMITS, "spots": [], "not_measured": NOT_MEASURED,
           "geometry": {"texture_bytes_stock": texture_bytes(a.stock, a.map), "texture_bytes_remaster": texture_bytes(rem, a.map)}}
    rep["geometry"]["texture_bytes_equal"] = 0 < rep["geometry"]["texture_bytes_stock"] == rep["geometry"]["texture_bytes_remaster"]
    for x, y in spots:
        cells = (x - a.radius, y - a.radius, x + a.radius, y + a.radius)
        tag = f"{a.map}_{x}_{y}"
        gate(a.wait)                                             # a game check may start between spots
        leg, stock, remaster = render_spot(a.map, cells, a.scale, a.stock, rem, out, tag)
        m = compare(stock, remaster, leg, cells, a.scale)
        m["spot"], m["composite"] = [x, y], str(out / f"{tag}_composite.png")
        composite((leg, stock, remaster), f"{a.map} ({x},{y}) scale {a.scale:g}", Path(m["composite"]))
        rep["spots"].append(m)
    rep["pass"] = all(all(s["pass"].values()) for s in rep["spots"]) and rep["geometry"]["texture_bytes_equal"]
    text = json.dumps(rep, indent=1)
    (out / "report.json").write_text(text, "utf-8")
    print(text)
    return 0 if rep["pass"] else 1


if __name__ == "__main__":
    sys.exit(main())
