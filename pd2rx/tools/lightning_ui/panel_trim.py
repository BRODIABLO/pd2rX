"""Rebuild the three Lightning panel backgrounds from the accepted Pass 6 sprites."""
import argparse
import hashlib
import json
from pathlib import Path

PANEL = Path("files/data/hd/global/ui/panel/pd2rx/lightning")
RECEIPT = Path("pd2rx/docs/lightning-ui/panel-trim.json")
SKILL = "skill_frame"
# Native HD bounds, exclusive ends. Leave both controller side rails in place.
# All interior separators, including the central flourish, come from Pass 6.
TRIM = {
    "character_sheet_character_background": (20, ((130, 190), (1349, 1377))),
    "pad_charactersheet_v2_charactersheet_bg": (32, ((121, 186), (1266, 1295))),
    SKILL: (16, ((139, 146),)),
}
SUFFIXES = (".sprite", ".lowend.sprite")


def apply_trim(root, hashes, *, skills_only=False):
    """Check the previous digest before updating a full or skill-only manifest."""
    changes = json.loads((root / RECEIPT).read_bytes())
    assert set(changes) == {(PANEL / (key + suffix)).as_posix()
                            for key in TRIM for suffix in SUFFIXES}
    for name, entry in changes.items():
        if skills_only and not Path(name).name.startswith(SKILL + "."):
            continue
        assert hashes[name] == entry["before"] != entry["after"], name
        hashes[name] = entry["after"]


def build(before, output):
    # Validation of an integrated checkout only needs the standard library.
    from panels import load, paste, R
    from r2 import panel

    changes = {}
    for key, (inset, bands) in TRIM.items():
        hd, low = (PANEL / (key + suffix) for suffix in SUFFIXES)
        raw, full, _, frames = load(before / hd)
        small, half, _, low_frames = load(before / low)
        assert frames == low_frames == 1
        assert full.resize(half.size, R).tobytes() == small[40:], low
        stone = panel(full.size)
        for top, end in bands:
            rect = (inset, top, full.width - inset, end)
            assert full.crop(rect).tobytes() != stone.crop(rect).tobytes(), (key, top)
            paste(stone, full, rect)
        if key == SKILL:
            assert full.tobytes() == stone.tobytes()
        for name, source, image in ((hd, raw, full), (low, small, full.resize(half.size, R))):
            result = source[:40] + image.tobytes()
            assert len(result) == len(source) and result[43::4] == source[43::4], name
            changes[name.as_posix()] = {"before": hashlib.sha256(source).hexdigest(),
                                        "after": hashlib.sha256(result).hexdigest()}
            target = output / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(result)
    receipt = output / RECEIPT
    receipt.parent.mkdir(parents=True, exist_ok=True)
    receipt.write_text(json.dumps(changes, indent=2, sort_keys=True) + "\n", encoding="utf8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if not __debug__ or args.before.resolve() == args.output.resolve():
        parser.error("Use a separate output directory and enable assertions")
    build(args.before, args.output)
