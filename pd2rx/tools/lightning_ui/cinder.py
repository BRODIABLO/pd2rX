"""Bake Engraved Bronze only at the outside perimeter of the resolved Lightning UI.

The input is the final merged destination map. Never reframe individual grids,
tabs, controls, interior overlays or earlier art layers under those resources.
"""
from hashlib import sha256
from pathlib import Path
from io import BytesIO
import json
import struct
from zipfile import ZipFile

import numpy as np
from PIL import Image

from masters import source

PREFIX = "pd2rX.mpq/data/hd/global/ui/"
ALTAR = "panel/pd2r/altar_bg"
SIDES = ("left", "top", "right", "bottom")


def digest(data):
    return sha256(data).hexdigest()


def pixels(raw):
    magic, version, fw, w, h, _, count = struct.unpack_from("<4sHH4I", raw)
    if magic.lower() != b"spa1" or version != 31 or count != 1 or fw != w or len(raw) != 40 + 4*w*h:
        raise ValueError("Expected a single-frame native RGBA sprite")
    return np.frombuffer(raw, np.uint8, offset=40).reshape(h, w, 4)


def frame(kit, job):
    with Image.open(BytesIO(kit[job["overlay"]])) as image:
        art = np.asarray(image.convert("RGBA"))
    left, top, right, bottom = job["rect"]
    # HD mercenary canvases have transparent padding on the final row
    # and sometimes column. Shorten a straight span, never the corner.
    if job["overlay"].startswith("bronze/pd2rx_mercenary_c/"):
        for axis, end in enumerate((bottom, right)):
            if art.shape[axis] == end + 1:
                art = np.delete(art, end // 2, axis=axis)
    if art.shape[0] < bottom or art.shape[1] < right:
        raise ValueError(job["overlay"])
    return art[top:bottom, left:right]


def render(raw, job, kit, stone):
    src = pixels(raw)
    out = src.copy()
    left, top, right, bottom = job["rect"]
    dst = out[top:bottom, left:right]
    width, height = job["parent"]
    x, y = job["origin"]
    h, w = dst.shape[:2]
    if min(left, top, x, y) < 0 or right-left != w or bottom-top != h or x+w > width or y+h > height:
        raise ValueError("Invalid parent crop")
    art = frame(kit, job)
    # Disjoint panel slices share the same parent coordinates and rail phase.
    yy, xx = np.ogrid[y:y+h, x:x+w]
    distances = (xx, yy, width-1-xx, height-1-yy)
    clean = np.zeros((h, w), bool)
    outer = clean.copy()
    for distance, band, clearance in zip(distances, job["bands"], job["limits"], strict=True):
        clean |= distance < band
        outer |= distance < min(clearance, job["band"])
    for corner, (cw, ch) in job.get("corner_masks", {}).items():
        cx = 0 if corner[1] == "l" else w-cw
        cy = 0 if corner[0] == "t" else h-ch
        clean[cy:cy+ch, cx:cx+cw] = True
    if "sample" in job:
        sx, sy, ex, ey = job["sample"]
        stone = src[sy:ey, sx:ex]
    visible = dst[:, :, 3] != 0
    clean &= visible
    cy, cx = np.where(clean)
    dst[cy, cx] = stone[(cy+y) % len(stone), (cx+x) % stone.shape[1]]
    # Opaque stone squares in the corner PNGs are not frame artwork.
    # Only the two audited controller cutouts can extend past the band.
    repair = np.zeros_like(outer)
    for start, t, r, b in job.get("repairs", []):
        repair[t:b, start:r] = src[top:bottom, left:right][t:b, start:r, 3] < 255
    ink = (art[:, :, 3] != 0) & (outer | repair)
    dst[ink] = art[ink]
    dst[~ink, 3] = src[top:bottom, left:right, 3][~ink]
    allowed = np.zeros(src.shape[:2], bool)
    allowed[top:bottom, left:right] = clean | ink
    metal = np.zeros_like(allowed)
    metal[top:bottom, left:right] = ink
    return out, allowed, metal


def validate(raw, result, allowed, ink):
    src = pixels(raw)
    changed = np.any(result != src, axis=2)
    if (not changed.any() or np.any(changed & ~allowed) or np.any(changed & ~ink & (src[:, :, 3] == 0))
            or not np.array_equal(result[:, :, 3][~ink], src[:, :, 3][~ink])):
        raise ValueError("Exterior mask or alpha violation")
    return raw[:40] + result.tobytes(), int(changed.sum())


def inputs(folder, spec, stone_raw):
    kit = {}
    for name, expected in spec["kit"].items():
        data = (folder / name).read_bytes()
        if digest(data) != expected:
            raise ValueError(name)
        kit[name] = data
    if len(kit) != 126 or digest(stone_raw) != spec["stone_sha256"]:
        raise ValueError("Engraved Bronze kit or current charcoal donor changed")
    stone = pixels(stone_raw)[270:430, 180:480]
    if stone[:, :, :3].max() > 40 or stone[:, :, 3].min() != 255:
        raise ValueError("Charcoal donor is not clear")
    return kit, stone


def bake(raw, job, folder, kit, stone):
    if digest(raw) != job["before"]:
        raise ValueError("Unreviewed source. Inspect its exterior before rebasing the job.")
    b, allowed, ink = render(raw, job, kit, stone)
    if "patch" in job:
        # The packaged pixels contain the old inset. Keep their independently
        # reviewed cleanup boundary, then add just the shifted frame ink.
        patch = folder / job["patch"]
        if digest(patch.read_bytes()) != job["patch_sha256"]:
            raise ValueError(patch)
        with ZipFile(patch) as archive:
            meta = json.loads(archive.read("metadata.json"))
            mask = archive.read("allowed-mask.bin")
        if (meta["source_sha256"] != job["before"] or meta["header_hex"] != raw[:40].hex()
                or digest(mask) != meta["reviewed_exterior_mask_sha256"]):
            raise ValueError("Invalid Engraved Bronze reference mask")
        reviewed = np.unpackbits(np.frombuffer(mask, np.uint8))[:allowed.size].reshape(allowed.shape)
        if np.any(allowed & ~(ink | reviewed.astype(bool))):
            raise ValueError("Frame cleanup exceeds its original reviewed mask")
    return validate(raw, b, allowed, ink)


def compose(root, merged, output, *, standard=False):
    folder = root / "pd2rx/lightning-ui/cinder"
    spec = json.loads((folder / "frames.json").read_bytes())
    ui = root / "files/data/hd/global/ui"
    kit, stone = inputs(folder, spec, (ui / "panel/panel_bg.sprite").read_bytes())
    thin = root / "pd2rx/lightning-ui/thin" / PREFIX
    jobs = spec["panels"]
    if len(jobs) != spec["pairs"]*2:
        raise ValueError("Incomplete exterior set")
    if standard:
        optional = json.loads((folder.parent / "thin.json").read_bytes())["inputs"]
        jobs = {k: j for k, j in jobs.items() if PREFIX + k not in optional}
        if len(jobs) != 108:
            raise ValueError("Expected 108 standard Bronze frames")
    if output is not None:
        output.mkdir(parents=True, exist_ok=False)
    for key, job in jobs.items():
        hd = key.replace(".lowend.sprite", ".sprite")
        if (hd not in jobs or hd[:-7]+".lowend.sprite" not in jobs or ".." in key or
                Path(key).is_absolute() or "MainMenuBG_R" in key or "loading/" in key or "cathedral" in key.lower()):
            raise ValueError(key)
        dest = PREFIX + key
        if merged is None:
            path = thin / key if (thin / key).is_file() else source(root, ui.relative_to(root) / key)
        elif not standard and key in (ALTAR+".sprite", ALTAR+".lowend.sprite"):
            path = ui / key
        else:
            path, expected = merged[dest]
            if expected != job["before"]:
                raise ValueError(dest)
        raw = path.read_bytes()
        if digest(raw) != job["before"]:
            raise ValueError(f"Engraved Bronze source drift at {key}")
        data, count = bake(raw, job, folder, kit, stone)
        if digest(data) != job["after"] or count != job["changed"]:
            raise ValueError(f"Unexpected frame result for {dest}")
        if output is not None:
            target = output / key
            target.parent.mkdir(parents=True, exist_ok=True)
            with target.open("xb") as stream:
                stream.write(data)
            merged[dest] = (target, job["after"])
    print(f"Engraved Bronze verified {len(jobs)} native exteriors, including paired HD and low-end crops.")
