"""Repainted guide sheets cut back to per-tile 4x art for the 2.5D maps (#2921, HR-04 of #2842): registration, colour
lock and gates, art and provenance written to the content-addressed art store.

    py -3 tools/pd2_art_register.py sheet --layout L.json --raw RAW.png --export DIR --up DIR [--store DIR]
                                          [--meta META.json] [--out REPORT.json] [--dry-run]

A sheet is a picture of up to COLS x ROWS slots of SLOT px on flat grey, one piece per slot, painted from a guide; its
layout lists the tiles it shows: {"name", "entries": [{"atlas": "<name>", "tile": "<tile>", "guide_box": [x0, y0, x1,
y1]}, ...]} (atlas and tile as in the export's tile table, `<atlas>_atlas.json`; guide_box: where the guide drew the
tile's whole 4x cell, in sheet px, which gives its slot and the scale the painted piece is expected at). EXPORT is a stage 1x `--export` folder, UP the
pd2_25d_upscale.py `atlas` output built from it (the current 4x art, the reference). Per entry:

  register  the piece is what differs from the slot's border grey by more than GREY_DIFF, closed, specks dropped; its
            box is fitted onto the 4x cell's alpha box (without parts under SPECK of its opaque px when the whole box
            misses SCALE_RANGE, #3037; then also without the parts piece() drops, #3047), then moved by the phase correlation of its edges with the cell's (at most
            SHIFT_MAX px; a box in range but over 5% off the guide's scale also drops piece()'s specks when that fits, #3076). A piece scaled out of SCALE_RANGE of the guide's, or whose detail sits further off, fails
            (moved or resized).
  lock      the pilot's maths (pd2r-2842 research doc 01 sections 2.4, 2.5): luma mean and spread matched to the 4x
            cell, 53% of its large-scale shading restored, chroma = the cell's plus 24% of the painted difference,
            feathered back to the cell at the rim; flat dark floor areas keep the cell. A cell with no area left to lock (a
            flat one-colour floor, #3049) keeps its 4x cell and fails `flat` unless owner-accepted per tile sha. Then
            MXL2012-D2R's corrections (pd2_art_mxl.py): floors match_paving_tone and clear_void_floors, sprites lift_shadows.
  alpha     always the 4x cell's: the painting never changes a silhouette.
  gates     alpha equal to the pipeline's; pd2_25d_upscale.check_cell (ALPHA_LOSS_MAX, HALO_MAX, SEAM_MAX) against
            the 1x cell; residual offset after the fit (edge phase correlation against the low-passed 4x cell) at
            most OFFSET_MAX px; mean luma shift at most LUMA_SHIFT_MAX levels; dE00 of the mean colour at most DE00_MAX.
            Only seam, halo and alpha fail a tile (owner, #2925); the offset, luma and dE00 readings stay in the row's
            report_only. A tile the owner accepted on a gate is listed with its reason in data/pd2_art/owner-accepted.json.

keep_rim (#2927) runs after the lock on every tile that is not a floor: each piece's edge columns, RIM px deep, take the
4x cell's mean luma, row by row from the piece's own left and right edge, so a painted rim brighter or darker than its
cell does not read as a line where the piece meets its neighbour; a side that still shows a line then takes the rest
row by row (keep_rim_rows, #3045). The halo gate averages the whole edge band and the seam
gate reads floors only, so neither catches such a line; it was opt-in until #3003's Act 1 tents showed them (#3018).

A tile that passes is written to the store as a PNG (RGBA, the 4x cell's size), keyed for lookup by tile_sha: sha256
of the 1x cell's size, alpha and opaque RGB, so one painting serves every atlas and map that lays the tile. Then one
provenance JSON per sheet (layout, raw sha, input atlas shas, META's fields such as prompt, model, guide and mask
shas, date, reviewer, approver; every entry's gates and art sha) goes in too; --out gets a copy with its sha. Store
objects are immutable: an existing object whose bytes do not hash to its name stops the run (never rewritten).
Exit 1 when any entry fails; the passing ones are still stored. No network, no model call.

Store: --store, else PD2R_ART_STORE (one is required, also for --dry-run); layout of the toolkit's assetkit.store
(objects/sha256/<2 hex>/<sha256>), published exclusively (put). --out must be a new file outside the store.
"""
import argparse
import hashlib
import io
import json
import math
import os
import sys
import tempfile
from pathlib import Path

import numpy as np

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import pd2_25d_upscale as U  # noqa: E402
import pd2_art_mxl as MXL  # noqa: E402

VERSION = "pd2_art_register/1"
ACCEPTED = HERE / "data" / "pd2_art" / "owner-accepted.json"
SCALE = 4
SLOT, COLS, ROWS = 512, 3, 2               # the pilot's sheet: 1536 x 1024, 6 slots
GREY_DIFF = 13                             # a piece pixel differs from the slot's grey by more than this
PIECE_MIN = 1800                           # px of the largest piece component in a slot (else of all its kept parts, #3037)
SCALE_RANGE = ((0.68, 1.42), (0.67, 1.44))  # x, y: painted box over the guide's box of the cell's alpha
SPECK = 0.005                              # share of the cell's opaque px: a part this small is left out of its box (#3037)
SHIFT_MAX = 16.0                           # px at 4x: the fit's move after the box fit (#2925: a whole-sprite shift of up to 16 is corrected)
OFFSET_MAX = 2.0                           # px at 4x: residual offset after the fit
LUMA_SHIFT_MAX = 1.0                       # levels: mean luma of the art against the 4x cell
COARSE, COARSE_PASSES = 8, 4               # painted px, passes: above this scale the art keeps the 4x cell's luma
LOCAL_BLOCK = (160, 80)                    # 4x px (w, h): a quarter of a floor cell each way
LOCAL_LUMA_MAX = 1.0                       # levels: mean luma of any LOCAL_BLOCK of the art against the 4x cell's (#2924:
                                           # pd2_art_qa holds every map cell to 1.0, and a wall sprite spans several)
DE00_MAX = 3.0                             # dE00 of the art's mean colour against the 4x cell's
LUMA = np.array([0.21, 0.72, 0.07], np.float32)   # the pilot's luma for the lock


class RegisterError(ValueError):
    pass


class NoLockArea(RegisterError):
    """The lock area is empty: a flat one-colour or too thin cell, which the lock leaves to the 4x cell everywhere (#3049)."""


# ---- small image helpers (numpy only) ----------------------------------------------------------------------------------
def shrink(m: np.ndarray, n: int) -> np.ndarray:
    return ~U._grow(~m, n)    # outside the picture counts as inside the mask, as scipy's distance transform


def blur(a: np.ndarray, sigma: float) -> np.ndarray:
    """Gaussian blur of a 2-D array, zero outside (only used normalised by the blurred weight, or on masks)."""
    def g(n):
        i = np.arange(n, dtype=np.float32)
        return np.exp(-0.5 * ((i[:, None] - i[None, :]) / sigma) ** 2) / (sigma * math.sqrt(2 * math.pi))
    return g(a.shape[0]) @ a.astype(np.float32) @ g(a.shape[1]).T


def masked_blur(v: np.ndarray, w: np.ndarray, sigma: float) -> np.ndarray:
    return blur(v * w, sigma) / np.clip(blur(w, sigma), 0.001, None)


def depth(m: np.ndarray, cap: int) -> np.ndarray:
    """Distance of each pixel of `m` to its outside (1 next to it), by erosion, up to `cap`."""
    d, cur = np.zeros(m.shape, np.float32), m.copy()
    for _ in range(cap):
        if not cur.any():
            break
        d += cur
        cur = shrink(cur, 1)
    return d


def components(m: np.ndarray) -> np.ndarray:
    """4-connected labels of `m` (0 = background), from row runs and a union-find."""
    parent, runs, prev = [], [], []

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    for y, row in enumerate(m):
        edges = np.flatnonzero(np.diff(np.concatenate(([0], row.astype(np.int8), [0]))))
        cur = []
        for x0, x1 in zip(edges[::2], edges[1::2]):
            k = len(parent)
            parent.append(k)
            for p0, p1, pk in prev:
                if p0 < x1 and x0 < p1:
                    a, b = find(pk), find(k)
                    parent[max(a, b)] = min(a, b)
            cur.append((x0, x1, k))
            runs.append((y, x0, x1, k))
        prev = cur
    lab = np.zeros(m.shape, np.int32)
    for y, x0, x1, k in runs:
        lab[y, x0:x1] = find(k) + 1
    return lab


def fill(rgb: np.ndarray, known: np.ndarray) -> np.ndarray:
    """Unknown pixels filled from the known ones around them (pull-push over halved copies)."""
    if known.all() or not known.any():
        return rgb
    h, w = known.shape
    H, W = h + h % 2, w + w % 2
    k = np.pad(known.astype(np.float32), ((0, H - h), (0, W - w)))
    c = np.pad(rgb * known[..., None], ((0, H - h), (0, W - w), (0, 0)))
    ks = k.reshape(H // 2, 2, W // 2, 2).sum((1, 3))
    cs = c.reshape(H // 2, 2, W // 2, 2, 3).sum((1, 3))
    small = fill(cs / np.maximum(ks, 1)[..., None], ks > 0)
    return np.where(known[..., None], rgb, small.repeat(2, 0).repeat(2, 1)[:h, :w])


def resize(a: np.ndarray, size: tuple, nearest: bool = False) -> np.ndarray:
    from PIL import Image
    return np.asarray(Image.fromarray(a).resize(size, Image.Resampling.NEAREST if nearest else Image.Resampling.LANCZOS))


# ---- register, lock ----------------------------------------------------------------------------------------------------
def kept(sizes: np.ndarray) -> np.ndarray:
    """Component sizes (0 = background) -> the parts a piece keeps: not a speck under 22 px or 0.8% of the largest."""
    return sizes >= max(22, sizes.max() * 0.008)


def piece(slot: np.ndarray) -> tuple:
    """(mask, box l t r b) of the painted piece in one slot (uint8 RGB)."""
    d = slot.astype(np.float32)
    rim = np.concatenate((d[:15].reshape(-1, 3), d[-15:].reshape(-1, 3), d[:, :14].reshape(-1, 3), d[:, -14:].reshape(-1, 3)))
    fg = np.abs(d - np.median(rim, axis=0)).max(axis=2) > GREY_DIFF
    lab = components(shrink(U._grow(fg, 2), 2))
    sizes = np.bincount(lab.ravel())
    sizes[0] = 0
    keep = kept(sizes)
    # a cell in several parts is painted in parts (#3037); scattered noise specks are not a piece
    if sizes.max() <= PIECE_MIN and (sizes[keep].sum() <= PIECE_MIN or sizes.max() <= PIECE_MIN // 4):
        raise RegisterError(f"no piece in the slot (largest {sizes.max()} px, {sizes[keep].sum()} px in all)")
    found = keep[lab]
    y, x = np.nonzero(found)
    return found, (int(x.min()), int(y.min()), int(x.max()) + 1, int(y.max()) + 1)


def register(slot: np.ndarray, B: np.ndarray, guide: tuple, keep_moved: bool = False) -> tuple:
    """-> (candidate RGB float at the 4x cell's size, piece box in the slot, 4x px per painted px, the fit's move).
    `guide`: (x, y) scale the guide drew the 4x cell at. keep_moved: the owner accepted this tile on the `moved` gate
    (owner-accepted.json): a piece too far off is not moved back, it stays where the painting landed (#2926)."""
    found, (pl, pt, pr, pb) = piece(slot)
    opaque = B[..., 3] > 0.18 * 255
    if not opaque.any():
        raise RegisterError("the 4x cell has no alpha")
    (x0, x1), (y0, y1) = SCALE_RANGE

    def fit(m):
        ys, xs = np.nonzero(m)
        tx, ty, tw, th = int(xs.min()), int(ys.min()), int(xs.max()) + 1 - int(xs.min()), int(ys.max()) + 1 - int(ys.min())
        sx, sy = (pr - pl) / tw, (pb - pt) / th
        return (tx, ty, tw, th, sx, sy), x0 < sx / guide[0] < x1 and y0 < sy / guide[1] < y1
    def off(f):
        return max(abs(f[4] / guide[0] - 1), abs(f[5] / guide[1] - 1))
    full, ok = fit(opaque)
    if ok and off(full) > 0.05:   # a speck piece() drops can squeeze the fit and still be in range (#3076)
        lab = components(opaque)
        sizes = np.bincount(lab.ravel())
        sizes[0] = 0
        body = fit(kept(sizes)[lab])[0] if kept(sizes).any() else full
        full = body if off(body) <= 0.05 else full
    tx, ty, tw, th, sx, sy = full
    if not ok:   # the painting leaves out a cell's detached specks (one opaque dot at its far edge doubles the box, #3037)
        lab = components(opaque)
        sizes = np.bincount(lab.ravel())
        sizes[0] = 0
        body, ok = fit((sizes >= min(SPECK * sizes.sum(), sizes.max()))[lab])
        if not ok:   # piece()'s own speck rule on the cell too: a speck the painting keeps but piece() drops (#3047)
            body, ok = fit(kept(sizes)[lab])
        if not ok:
            raise RegisterError(f"piece is {sx / guide[0]:.2f} x {sy / guide[1]:.2f} of the guide's ({body[4] / guide[0]:.2f} x "
                                f"{body[5] / guide[1]:.2f} without specks; box {[pl, pt, pr, pb]}): moved or resized")
        tx, ty, tw, th, sx, sy = body
    art = resize(np.ascontiguousarray(slot[pt:pb, pl:pr]), (tw, th)).astype(np.float32)
    mask = resize(found[pt:pb, pl:pr].astype(np.uint8) * 255, (tw, th), nearest=True) > 0

    def place(dy, dx):
        cand, known = np.zeros(B.shape[:2] + (3,), np.float32), np.zeros(B.shape[:2], bool)
        H, W = known.shape
        y0, x0, y1, x1 = max(ty + dy, 0), max(tx + dx, 0), min(ty + dy + th, H), min(tx + dx + tw, W)
        cand[y0:y1, x0:x1] = art[y0 - ty - dy:y1 - ty - dy, x0 - tx - dx:x1 - tx - dx]
        known[y0:y1, x0:x1] = mask[y0 - ty - dy:y1 - ty - dy, x0 - tx - dx:x1 - tx - dx]
        return fill(cand, known)
    cand = place(0, 0)
    dy, dx = offset(cand, B)
    if math.hypot(dy, dx) > SHIFT_MAX and keep_moved:
        return cand, [pl, pt, pr, pb], 2 / (sx + sy), [0, 0]
    if math.hypot(dy, dx) > SHIFT_MAX:
        raise RegisterError(f"painted detail sits {dy:+d}, {dx:+d} px off its cell after the box fit: moved")
    return (place(-dy, -dx) if dy or dx else cand), [pl, pt, pr, pb], 2 / (sx + sy), [-dy, -dx]


def normalize(source: np.ndarray, cand: np.ndarray, a: np.ndarray, mask: np.ndarray, k: float) -> np.ndarray:
    """The pilot's lock: painted luma matched in mean and spread, the source's broad shading partly restored, chroma
    mostly the source's; lifted back by the mask-weighted mean change."""
    sy, gy = source @ LUMA, cand @ LUMA
    area = mask > 0.40
    if not area.any():
        raise NoLockArea("no area to lock (flat one-colour or thin cell)")
    y = (gy - gy[area].mean()) * np.clip(sy[area].std() / max(1, gy[area].std()), 0.72, 1.24) + sy[area].mean()
    y = y + 0.53 * (masked_blur(sy, a, 22 * k) - masked_blur(y, a, 22 * k))
    sc, gc = source - sy[..., None], cand - gy[..., None]
    gc += sc[area].mean(0) - gc[area].mean(0)
    chroma = sc + 0.24 * np.clip(gc - sc, -15, 15)
    return y[..., None] + chroma - np.sum((y - sy) * mask) / mask.sum()


def lock(B: np.ndarray, cand: np.ndarray, floor: bool, k: float) -> np.ndarray:
    """-> RGB float: the candidate locked to the 4x cell B and feathered into it (pilot constants, in painted px, x k)."""
    source, a = B[..., :3].astype(np.float32), B[..., 3].astype(np.float32) / 255
    dist = depth(a > 0.72, int(16 * k) + 2)
    if floor:
        feather = np.clip((dist - 2 * k) / (10 * k), 0, 1)
        y = source @ LUMA
        local = masked_blur(y, a, 3 * k)
        flat = (masked_blur(np.abs(y - local), a, 4 * k) < 0.65) & (np.abs(local - 48) < 9) & (a > 0.82)
        feather *= 1 - blur(flat.astype(np.float32), 2 * k)   # flat dark ice and void keep the cell
        amount = 0.96
    else:
        feather, amount = a * np.clip((dist - 0.4 * k) / (6 * k), 0, 1), 0.94
    art = normalize(source, cand, a, feather, k)
    w = (amount * feather)[..., None]
    return source * (1 - w) + art * w


def keep_coarse(px: np.ndarray, B: np.ndarray, k: float) -> None:
    """The 4x cell's luma above COARSE painted px, in full and last (after the lock's chroma and MXL's corrections, in
    the gates' luma), so every map cell keeps its mean (#2924); in place."""
    a = B[..., 3].astype(np.float32) / 255
    for _ in range(COARSE_PASSES):   # each pass takes back what the last one's blur spilled across a block border
        d = masked_blur(U._lum(B) - U._lum(px), a, COARSE * k)
        px[..., :3] = np.clip(np.rint(px[..., :3] + d[..., None]), 0, 255).astype(np.uint8)


RIM = 16   # painted px: how far in from a piece's left and right edge the luma is matched to the 4x cell's
VISIBLE = 128                      # alpha from which a 4x px is drawn solid: a row's visible edge (the fringe below is soft)
EDGE_STEP, EDGE_LEN = 8, 24       # a side reads as a line: its first visible column, blurred along y, more than EDGE_STEP
                                   # luma off the cell's on at least EDGE_LEN rows (6 classic px; a rim is often local, #3045)
ROW_SIGMA = 6.0                    # 4x px: the per-row rim shift is blurred along y only


def keep_rim(px: np.ndarray, B: np.ndarray) -> None:
    """Column by column inward from each row's first and last opaque pixel, RIM px deep, the art takes the 4x cell's mean
    luma: a painted rim brighter or darker than its cell's reads as a line along a piece's edge and fails the halo gate
    (#2927). The shifts are smoothed across columns and fade out at RIM. A side whose first visible column still reads as
    a line after that takes the rest row by row (keep_rim_rows, #3045); in place."""
    h, w = px.shape[:2]
    bop = px[..., 3] > 0
    rows = bop.any(1)
    first = np.where(rows, bop.argmax(1), 0)
    last = np.where(rows, w - 1 - bop[:, ::-1].argmax(1), 0)
    x = np.arange(w)[None, :]
    dl, dr = x - first[:, None], last[:, None] - x                # px from the row's left and right edge
    diff = U._lum(B) - U._lum(px)
    fade = np.clip((RIM - np.arange(RIM)) / 4, 0, 1)             # no step where the correction ends
    shift = np.zeros((h, w), np.float32)
    for d, other in ((dl, dr), (dr, dl)):
        near = bop & (d < RIM) & (d <= other)
        s = np.array([float(diff[near & (d == r)].mean()) if (near & (d == r)).sum() >= 8 else 0.0 for r in range(RIM)])
        s = np.convolve(np.pad(s, 1, mode="edge"), np.ones(3) / 3, mode="valid") * fade
        shift[near] = s[d[near]]
    px[..., :3] = np.clip(np.rint(px[..., :3] + shift[..., None]), 0, 255).astype(np.uint8)
    keep_rim_rows(px, B)


def keep_rim_rows(px: np.ndarray, B: np.ndarray) -> None:
    """#3045: one shift per depth cannot take out a rim whose error varies row by row, and depth from the first alpha > 0
    px mixes a soft fringe into the visible edge. On a side whose first visible column still reads as a line (EDGE_STEP, EDGE_LEN),
    depth counts from each row's first and last px of alpha >= VISIBLE, the leftover luma difference per row and depth is
    blurred along y (ROW_SIGMA) and taken out with the same RIM fade; fringe px outside the visible edge take depth 0's
    shift. A side without such a line is left as it is, byte for byte; in place."""
    h, w = px.shape[:2]
    bop, vop = px[..., 3] > 0, B[..., 3] >= VISIBLE
    rows = vop.any(1)
    if rows.sum() < 8:
        return
    first, last = vop.argmax(1), w - 1 - vop[:, ::-1].argmax(1)
    x = np.arange(w)[None, :]
    dl, dr = x - first[:, None], last[:, None] - x
    diff = U._lum(B) - U._lum(px)
    fade = np.clip((RIM - np.arange(RIM)) / 4, 0, 1)
    i = np.arange(h, dtype=np.float32)
    g = np.exp(-0.5 * ((i[:, None] - i[None, :]) / ROW_SIGMA) ** 2)
    ys = np.arange(h)[:, None]
    half = rows[:, None] & (2 * np.arange(RIM)[None, :] <= (last - first)[:, None])   # depth on this side of the middle
    shift = np.zeros((h, w), np.float32)
    for d, other, cols in ((dl, dr, first[:, None] + np.arange(RIM)), (dr, dl, last[:, None] - np.arange(RIM))):
        cols = np.clip(cols, 0, w - 1)
        wt = (vop[ys, cols] & half).astype(np.float32)
        s = (g @ (diff[ys, cols] * wt)) / np.clip(g @ wt, 1e-3, None) * (g @ wt > 1e-3)   # rows x depth
        if (np.abs(s[wt[:, 0] > 0, 0]) > EDGE_STEP).sum() < EDGE_LEN:   # no line on this side: left byte for byte
            continue
        near = bop & rows[:, None] & (d < RIM) & (d <= other)
        r = np.clip(d, 0, RIM - 1)
        yy = np.broadcast_to(ys, (h, w))
        shift[near] = s[yy[near], r[near]] * fade[r[near]]
    if shift.any():
        px[..., :3] = np.clip(np.rint(px[..., :3] + shift[..., None]), 0, 255).astype(np.uint8)


def correct(px: np.ndarray, S: np.ndarray, rect: list, floor: bool) -> None:
    """MXL2012-D2R's corrections on one cell (a one-cell atlas), in place."""
    places, rects = {"t": (0, 0)}, {"t": tuple(rect)}
    if floor:
        MXL.match_paving_tone(px, S, places, rects, SCALE, mains=None)
        MXL.clear_void_floors(px, S, places, rects, SCALE, 0)
    else:
        MXL.lift_shadows(px, S, places, rects, SCALE)


# ---- gates -------------------------------------------------------------------------------------------------------------
def lab(rgb) -> tuple:
    c = np.asarray(rgb, np.float64) / 255
    c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    xyz = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]]) @ c
    f = [v ** (1 / 3) if v > 216 / 24389 else (24389 / 27 * v + 16) / 116 for v in xyz / [0.95047, 1.0, 1.08883]]
    return 116 * f[1] - 16, 500 * (f[0] - f[1]), 200 * (f[1] - f[2])


def de00(lab1, lab2) -> float:
    """CIEDE2000 (Sharma, Wu, Dalal 2005)."""
    (L1, a1, b1), (L2, a2, b2) = lab1, lab2
    cb = (math.hypot(a1, b1) + math.hypot(a2, b2)) / 2
    g = 0.5 * (1 - math.sqrt(cb ** 7 / (cb ** 7 + 25 ** 7)))
    a1, a2 = a1 * (1 + g), a2 * (1 + g)
    c1, c2 = math.hypot(a1, b1), math.hypot(a2, b2)
    h1, h2 = math.degrees(math.atan2(b1, a1)) % 360, math.degrees(math.atan2(b2, a2)) % 360
    dh = 0.0 if c1 * c2 == 0 else (h2 - h1 + 180) % 360 - 180
    dH = 2 * math.sqrt(c1 * c2) * math.sin(math.radians(dh / 2))
    lb, cb = (L1 + L2) / 2, (c1 + c2) / 2
    if c1 * c2 == 0:
        hb = h1 + h2
    elif abs(h1 - h2) <= 180:
        hb = (h1 + h2) / 2
    else:
        hb = (h1 + h2 + 360) / 2 if h1 + h2 < 360 else (h1 + h2 - 360) / 2
    t = (1 - 0.17 * math.cos(math.radians(hb - 30)) + 0.24 * math.cos(math.radians(2 * hb))
         + 0.32 * math.cos(math.radians(3 * hb + 6)) - 0.20 * math.cos(math.radians(4 * hb - 63)))
    rc = 2 * math.sqrt(cb ** 7 / (cb ** 7 + 25 ** 7))
    rt = -math.sin(math.radians(60 * math.exp(-((hb - 275) / 25) ** 2))) * rc
    sl = 1 + 0.015 * (lb - 50) ** 2 / math.sqrt(20 + (lb - 50) ** 2)
    sc, sh = 1 + 0.045 * cb, 1 + 0.015 * cb * t
    dl, dc, dh = (L2 - L1) / sl, (c2 - c1) / sc, dH / sh
    return math.sqrt(dl * dl + dc * dc + dh * dh + rt * dc * dh)


def offset(cand: np.ndarray, B: np.ndarray) -> tuple:
    """(dy, dx) px the candidate's detail sits from the 4x cell's: phase correlation of their low-passed edges inside
    the cell's alpha, eroded and softened so the shared window does not pull the peak to zero."""
    win = blur(shrink(B[..., 3] > 127, 4).astype(np.float32), 4)
    if win.sum() < 64:
        return 0, 0

    def edges(rgb):
        y = blur(rgb[..., :3].astype(np.float32) @ LUMA, 3)
        e = np.hypot(*np.gradient(y))
        return (e - (e * win).sum() / win.sum()) * win
    f = np.fft.fft2(edges(cand)) * np.conj(np.fft.fft2(edges(B)))
    r = np.fft.ifft2(f / (np.abs(f) + 1e-6 * np.abs(f).max())).real
    dy, dx = np.unravel_index(int(np.argmax(r)), r.shape)
    h, w = r.shape
    return int(dy - h if dy > h // 2 else dy), int(dx - w if dx > w // 2 else dx)


def local_shift(out: np.ndarray, B: np.ndarray) -> float:
    """The largest |mean luma change| over the LOCAL_BLOCK blocks of the cell that are at least half opaque."""
    use, d = B[..., 3] > 0.75 * 255, U._lum(out) - U._lum(B)
    bw, bh = LOCAL_BLOCK
    worst = 0.0
    for y in range(0, B.shape[0], bh):
        for x in range(0, B.shape[1], bw):
            u = use[y:y + bh, x:x + bw]
            if u.sum() * 2 >= bw * bh:
                worst = max(worst, abs(float(d[y:y + bh, x:x + bw][u].mean())))
    return worst


def gates(label: str, S: np.ndarray, B: np.ndarray, out: np.ndarray, cand: np.ndarray, grown: int) -> tuple:
    """-> (problems, metrics) of the art `out` for the 1x cell S and its 4x cell B."""
    problems, seam, halo = U.check_cell(label, S, out, SCALE, grown)
    report_only = []   # #2925 (owner): only seam, halo and alpha fail a tile; offset, luma and dE00 are reported, never fail
    if not np.array_equal(out[..., 3], B[..., 3]):
        problems.append(f"{label}: alpha differs from the pipeline's")
    use = B[..., 3] > 0.75 * 255
    shift = float((U._lum(out) - U._lum(B))[use].mean()) if use.any() else 0.0
    de = de00(lab(B[..., :3][use].mean(0)), lab(out[..., :3][use].mean(0))) if use.any() else 0.0
    off = math.hypot(*offset(cand, B))
    if off > OFFSET_MAX:
        report_only.append(f"{label}: offset {off:.1f} px after the fit")
    if abs(shift) > LUMA_SHIFT_MAX:
        report_only.append(f"{label}: mean luma shift {shift:+.2f} levels")
    local = local_shift(out, B)
    if local > LOCAL_LUMA_MAX:
        report_only.append(f"{label}: local luma shift {local:.2f} levels")
    if de > DE00_MAX:
        report_only.append(f"{label}: mean colour dE00 {de:.2f}")
    return problems, {"offset_px": round(off, 2), "luma_shift": round(shift, 3), "local_luma_shift": round(local, 3), "de00": round(de, 3),
                      "seam_ratio": None if seam is None else round(seam, 3), "halo": None if halo is None else round(halo, 2),
                      "report_only": report_only}


# ---- tiles, store ------------------------------------------------------------------------------------------------------
def tile_sha(S: np.ndarray) -> str:
    """The tile's identity: sha256 of its 1x cell's size, alpha and opaque RGB (transparent RGB zeroed)."""
    px = S.copy()
    px[..., :3][px[..., 3] == 0] = 0
    return hashlib.sha256(b"pd2r-tile/1 %d %d " % (px.shape[1], px.shape[0]) + px.tobytes()).hexdigest()


def png(px: np.ndarray) -> bytes:
    from PIL import Image
    b = io.BytesIO()
    Image.fromarray(px).save(b, "PNG")
    return b.getvalue()


def put(data: bytes, store: Path) -> str:
    """Bytes into the store (assetkit.store layout) -> sha256. Published exclusively: written under tmp/, hash checked,
    then hard-linked to its name, which fails when the name exists (no check-then-replace race); an existing object is
    only read, never rewritten."""
    digest = hashlib.sha256(data).hexdigest()
    obj = store / "objects" / "sha256" / digest[:2] / digest
    obj.parent.mkdir(parents=True, exist_ok=True)
    (store / "tmp").mkdir(parents=True, exist_ok=True)
    fd, tmp = tempfile.mkstemp(prefix=digest[:16] + ".", suffix=".part", dir=store / "tmp")
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
        if hashlib.sha256(Path(tmp).read_bytes()).hexdigest() != digest:
            raise RegisterError(f"store copy {tmp} does not hash equal")
        try:
            os.link(tmp, obj)
        except FileExistsError:
            pass
    finally:
        os.unlink(tmp)
    if hashlib.sha256(obj.read_bytes()).hexdigest() != digest:
        raise RegisterError(f"store object {obj} does not hash to its name: stop and report it (never rewrite it)")
    return digest


def out_path(out: str, store: Path) -> Path:
    """--out, refused inside the store or over an existing file."""
    p, root = Path(out).resolve(), store.resolve()
    if p == root or root in p.parents:
        raise RegisterError(f"--out {out} is inside the art store {store}")
    if p.exists():
        raise RegisterError(f"--out {out} exists: give a new path")
    return p


# ---- a sheet -----------------------------------------------------------------------------------------------------------
def sha_file(p: Path) -> str:
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def sheet(layout: dict, raw: np.ndarray, export: Path, up: Path, accept: dict = None) -> tuple:
    """-> (rows, art pixels by row index, input shas): every entry of one sheet registered, locked and gated."""
    from PIL import Image
    size = (COLS * SLOT, ROWS * SLOT)
    if raw.shape[1::-1] != size:
        raw = np.asarray(Image.fromarray(raw).resize(size, Image.Resampling.LANCZOS))
    if len(layout["entries"]) > COLS * ROWS:
        raise RegisterError(f"{layout['name']}: {len(layout['entries'])} entries, a sheet holds {COLS * ROWS}")
    atlases, inputs, rows, arts = {}, {}, [], {}
    for i, e in enumerate(layout["entries"]):
        name = e["atlas"]
        if name not in atlases:
            files = [export / f"{name}_atlas.png", export / f"{name}_atlas.json", up / f"{name}_atlas.png"]
            missing = [str(f) for f in files if not f.is_file()]
            if missing:
                raise RegisterError(f"missing {', '.join(missing)}")
            atlases[name] = (U.load(files[0]), json.loads(files[1].read_text(encoding="utf-8")), U.load(files[2]))
            inputs[name] = {"export_png": sha_file(files[0]), "export_json": sha_file(files[1]), "up_png": sha_file(files[2])}
        small, table, big = atlases[name]
        t = table["tiles"].get(e["tile"])
        if t is None:
            raise RegisterError(f"{layout['name']}: no tile {e['tile']!r} in {name}")
        (ax, ay), rect = t["atlas_xy"], t["sprite_rect"]
        w, h = rect[2] - rect[0], rect[3] - rect[1]
        S = small[ay:ay + h, ax:ax + w]
        B = big[ay * SCALE:(ay + h) * SCALE, ax * SCALE:(ax + w) * SCALE]
        floor = name.endswith("_floor")
        label = f"{layout['name']}/{i + 1} {name}/{e['tile']}"
        row = {"entry": i + 1, "atlas": name, "tile": e["tile"], "tile_sha256": tile_sha(S), "size": [w * SCALE, h * SCALE]}
        try:
            g = e["guide_box"]
            col, r = int((g[0] + g[2]) / 2 // SLOT), int((g[1] + g[3]) / 2 // SLOT)
            if not (0 <= col < COLS and 0 <= r < ROWS):
                raise RegisterError(f"guide_box {g} is off the sheet")
            cand, box, k, move = register(np.ascontiguousarray(raw[r * SLOT:(r + 1) * SLOT, col * SLOT:(col + 1) * SLOT, :3]),
                                          B, ((g[2] - g[0]) / (w * SCALE), (g[3] - g[1]) / (h * SCALE)),
                                          (accept or {}).get(row["tile_sha256"], {}).get("gate") == "moved")
            try:
                locked, flat = lock(B, cand, floor, k), []
            except NoLockArea:   # #3049: nothing to lock, so the tile keeps its 4x cell; fails unless accepted on gate `flat`
                locked, flat = B[..., :3], [f"{label}: no area to lock (flat one-colour or thin cell): keeps its 4x cell"]
            px = np.dstack([np.clip(np.rint(locked), 0, 255).astype(np.uint8), B[..., 3]])
            correct(px, S, rect, floor)
            keep_coarse(px, B, k)
            if not floor:   # a piece's painted rim is a line at its joins (#2927, #3018); floors have pad_floor_edges and the seam gate
                keep_rim(px, B)
            problems, metrics = gates(label, S, B, px, cand, U.FLOOR_GROWN if floor else 0)
            if flat and (accept or {}).get(row["tile_sha256"], {}).get("gate") == "flat":   # exact gate, never a substring
                row["accepted"], flat = {"problems": flat, "reason": accept[row["tile_sha256"]]["reason"]}, []
            problems = flat + problems
            # a tile the owner accepted on a named gate (tools/data/pd2_art/owner-accepted.json): the miss stays in the row, the art is stored
            acc = (accept or {}).get(row["tile_sha256"])
            ok = [p for p in problems if acc and acc["gate"] != "flat" and acc["gate"] in p]
            if ok:
                row["accepted"] = {"problems": ok, "reason": acc["reason"]}
                problems = [p for p in problems if p not in ok]
            if acc and acc["gate"] == "moved":   # kept where the painting landed (register: keep_moved)
                row["accepted"] = {"problems": ["moved"], "reason": acc["reason"]}
            row.update(generated_rect=[box[0] + col * SLOT, box[1] + r * SLOT, box[2] + col * SLOT, box[3] + r * SLOT],
                       fit_move=move, **metrics, problems=problems)
            if not problems:
                arts[i] = px
        except RegisterError as err:
            row["problems"] = [f"{label}: {err}"]
        rows.append(row)
    return rows, arts, inputs


def run(args) -> int:
    af = Path(args.accepted) if args.accepted else ACCEPTED
    accept = json.loads(af.read_text(encoding="utf-8")) if af.is_file() else {}
    store = args.store or os.environ.get("PD2R_ART_STORE")
    if not store:
        raise RegisterError("no art store: give --store or set PD2R_ART_STORE")
    store = Path(store)
    out = out_path(args.out, store) if args.out else None
    layout =json.loads(Path(args.layout).read_text(encoding="utf-8"))
    rows, arts, inputs = sheet(layout, U.load(args.raw)[..., :3], Path(args.export), Path(args.up), accept)
    for i, px in arts.items():
        data = png(px)
        rows[i]["art_sha256"] = hashlib.sha256(data).hexdigest() if args.dry_run else put(data, store)
        rows[i]["art_bytes"] = len(data)
    meta = json.loads(Path(args.meta).read_text(encoding="utf-8")) if args.meta else {}
    prov = {"tool": VERSION, "sheet": layout["name"], "layout": layout, "raw_sha256": sha_file(args.raw),
            "inputs": inputs, "meta": meta, "keep_rim": "not floor", "gates": {"ALPHA_LOSS_MAX": U.ALPHA_LOSS_MAX, "HALO_MAX": U.HALO_MAX,
            "SEAM_MAX": U.SEAM_MAX, "OFFSET_MAX": OFFSET_MAX, "LUMA_SHIFT_MAX": LUMA_SHIFT_MAX, "DE00_MAX": DE00_MAX},
            "entries": rows}
    data = (json.dumps(prov, indent=1, sort_keys=True) + "\n").encode()
    prov_sha = hashlib.sha256(data).hexdigest() if args.dry_run else put(data, store)
    if out:
        with open(out, "x", encoding="utf-8") as f:   # "x": never over a file that appeared since out_path
            f.write(json.dumps({"provenance_sha256": prov_sha, **prov}, indent=1, sort_keys=True) + "\n")
    failed = [p for r in rows for p in r["problems"]]
    for p in failed:
        print(p, file=sys.stderr)
    print(f"{layout['name']}: {len(arts)}/{len(rows)} tiles pass, provenance {prov_sha}"
          f"{' (dry run, nothing stored)' if args.dry_run else ''}")
    return 1 if failed else 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("sheet", help="register, lock and gate one sheet; store what passes")
    s.add_argument("--layout", required=True, help="the sheet's layout JSON")
    s.add_argument("--raw", required=True, help="the painted sheet")
    s.add_argument("--export", required=True, help="stage 1x --export folder")
    s.add_argument("--up", required=True, help="pd2_25d_upscale atlas output of that export")
    s.add_argument("--store", help="art store (default PD2R_ART_STORE; one is required)")
    s.add_argument("--meta", help="JSON of request fields for the provenance (prompt, model, guide sha, ...)")
    s.add_argument("--out", help="write the provenance and its sha here (a new file outside the store)")
    s.add_argument("--accepted", help="owner-accepted list {tile sha: {gate, reason}} (default tools/data/pd2_art/owner-accepted.json)")
    s.add_argument("--dry-run", action="store_true", help="store nothing")
    args = ap.parse_args(argv)
    try:
        return run(args)
    except RegisterError as err:
        raise SystemExit(f"pd2_art_register: {err}")


if __name__ == "__main__":
    sys.exit(main())
