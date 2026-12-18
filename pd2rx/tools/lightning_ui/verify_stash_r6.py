"""Check the C-frame bank and vendor controls without loading the game.

Use --root for a full tree. Supplying --before permits a delta-only --root
and also checks each state and symbol against its exact Pass 3 donor.
"""
from argparse import ArgumentParser
import json
from pathlib import Path
import re
from PIL import ImageChops

from stash_r6 import (BASE, CATEGORY, HD, HEADER, LEDGER, LOW, MANIFEST, MPQ, PAD,
                      PREVIOUS, SETS, UNIFIED, find_base, is_thin, path, read,
                      recipes, sha, signature)
from verify_stash import check_headers, difference


def walk(node):
    yield node
    for child in node.get("children", []):
        yield from walk(child)


def check_bindings(root, base_file):
    """Read the actual widgets, including transparent proxy and overlay pairs."""
    for pad in (False, True):
        name = "data/global/ui/layouts/"+("controller/" if pad else "")+"bankexpansionlayouthd.json"
        src = root("files/"+name).read_text(encoding="utf-8-sig")
        native = json.loads(re.sub(r",\s*([}\]])", r"\1", re.sub(r"//[^\n]*", "", src)))
        fields = {w["name"]: w.get("fields", {}) for w in walk(native)}
        tabs = fields["BankTabs"]
        expected = PAD+"additionalstash/ctrl_tabs_215_tga" if pad else "panel/stash/mkb_tabs_195_tga"
        assert tabs["filename"].lower().replace("\\", "/") == expected
        assert tabs["activeFrames"] == [1]*tabs["tabCount"] and tabs["inactiveFrames"] == [0]*tabs["tabCount"]
        for tier in range(1, 6):
            assert fields["pd2rTier"+str(tier)]["pressedFrame"] == 2
            assert fields["pd2rTier"+str(tier)+"On"]["normalFrame"] == 2
        if not base_file:
            continue

        base = json.loads(base_file.read_bytes())["inputs"]
        entry = base["pd2rX.mpq/"+name]
        # The manifest normally lives under Diablo/scratch/20261216-lightning-ui.
        source = base_file.parents[2]/entry["path"]
        if not source.is_file():
            continue
        raw = source.read_bytes()
        assert sha(raw) == entry["sha256"]
        bank = {w["name"]: w.get("fields", {}) for w in walk(json.loads(raw))}
        assert bank["BankTabs"]["activeFrames"] == [4]*5
        assert bank["BankTabs"]["inactiveFrames"] == [0]*5
        assert bank["BankTabs"]["disabledFrames"] == [-1, 3, 3, 3, 3]

        def alias(widget):
            return bank[widget]["filename"].replace("\\", "/").lower()

        for i in range(5, 10):
            assert alias("TabHover"+str(i)) == UNIFIED+"tabs_edge"
        for stem, names in (("Base", ["compendium/grail_base"+str(i) for i in range(24)]),
                            ("Set", [UNIFIED+"set_"+name for name in SETS])):
            for i, atlas in enumerate(names):
                button, selected = stem+"Filter"+str(i), stem+"Selected"+str(i)
                assert alias(button) == alias(selected) == atlas
                assert bank[button]["rect"] == bank[selected]["rect"]
                assert [bank[button][s+"Frame"] for s in ("normal", "hovered", "pressed", "disabled")] == [0, 1, 2, 3]
                assert bank[selected]["frame"] == 4
        for prefix, asset in (("OwnedFilter", "filter-modes"), ("FoundFilter", "ruby-modes")):
            assert alias(prefix) == UNIFIED+"filter-hit"
            for i in range(9):
                key = prefix+str(i)
                assert alias(key) == UNIFIED+asset and bank[key]["frame"] == i
        for i in range(1, 6):
            key = "pd2rTier"+str(i)+"On"
            assert alias(key) == UNIFIED+"maptier"
            assert [bank[key][s+"Frame"] for s in ("normal", "hovered", "pressed", "disabled")] == [4, 4, 2, 3]
        assert alias("convert") == UNIFIED+"transmutebutton-stash"
        assert [bank["convert"][s+"Frame"] for s in ("normal", "pressed", "hovered")] == [0, 1, 2]


def check_plate(frame, padding, symbol):
    w, h = frame.width, frame.height-padding
    assert frame.crop((0, 0, w, h)).getchannel("A").getextrema() == (255, 255)
    # Native jewel, mount and halo lived in the former descending tab extension.
    if padding:
        assert not any(frame.crop((0, h, w, frame.height)).tobytes())
    for box in [(0, 0, w, 1), (0, 0, 1, h), (0, h-1, w, h), (w-1, 0, w, h)]:
        assert frame.crop(box).getchannel("R").getextrema()[0] >= 20
    if not symbol:
        r, _, b, _ = frame.split()
        assert ImageChops.subtract(b, r).getextrema()[1] <= 12


def verify(root, before=None, base=None):
    def locate(relative):
        target = root/relative
        return target if target.is_file() or before is None else before/relative

    ledger = json.loads((root/LEDGER).read_bytes())
    data = (root/MANIFEST).read_bytes()
    assert sha(data) == ledger["manifest_sha256"]
    manifest = json.loads(data)
    assert manifest["sha256"] == ledger["thin_sha256"]
    assert ledger["before_thin_sha256"] == PREVIOUS and manifest["base_sha256"] == BASE
    patch = manifest["inputs"]
    assert len(patch) == 3126
    if base is None:
        try:
            base = find_base(before or root, root)
        except FileNotFoundError:
            pass
    if base:
        pinned = json.loads(base.read_bytes())["inputs"]
        assert signature(pinned) == BASE
        assert len(pinned | patch) == 3293 and signature(pinned | patch) == manifest["sha256"]
    check_bindings(locate, base)
    check_headers(lambda key: locate(patch[key]["path"]).read_bytes())

    expected, changed = set(), set()
    symbols = 0
    for key, role, states, reserve in recipes():
        for ext in (HD, LOW):
            name = path(key, ext).as_posix()
            expected.add(name)
            record = ledger["outputs"][name]
            assert role == record["profile"] and list(states) == record["states"]
            raw = (root/name).read_bytes()
            assert sha(raw) == record["sha256"] and sha(raw[:HEADER.size]) == record["header"], name
            if is_thin(key):
                changed.add(MPQ+key+ext)
                assert patch[MPQ+key+ext] == {"path": name, "sha256": sha(raw)}
            if key == "compendium/grail_base0":
                # Both All buttons must match through all five states, down to
                # their antialiasing, disabled finish and selected cinders.
                assert raw == (root/path(UNIFIED+"set_all", ext)).read_bytes(), name
            atlas, frames = read(raw)
            assert len(frames) == len(states)
            if before:
                old = (before/name).read_bytes()
                assert sha(old) == record["before"] and old[:HEADER.size] == raw[:HEADER.size]
                previous, donor = read(old)
                if key == "compendium/grail_base0":
                    donor = read((before/path(UNIFIED+"set_all", ext)).read_bytes())[1]
                tail = (len(frames)*frames[0].width, 0, *atlas.size)
                assert previous.crop(tail).tobytes() == atlas.crop(tail).tobytes()
                if role == "symbol":
                    template = read((before/path(CATEGORY, ext)).read_bytes())[1]
                    replacement = read((root/path(CATEGORY, ext)).read_bytes())[1]
            for i, frame in enumerate(frames):
                w, h = frame.size
                if role in ("bank", "secondary", "symbol"):
                    check_plate(frame, reserve if ext == HD else reserve//2, role == "symbol")
                if role in ("overlay", "field"):
                    assert frame.crop((w//3, h//3, w*2//3, h*2//3)).getbbox() is None
                if not before:
                    continue
                src = donor[i]
                delta = difference(frame, src)
                if role == "symbol":
                    symbol = difference(src, template[i])
                    assert symbol.getbbox() and not ImageChops.darker(symbol, delta).getbbox()
                    complement = symbol.point([255]+[0]*255)
                    assert not ImageChops.darker(complement, difference(frame, replacement[i])).getbbox()
                    symbols += 1
                if role in ("action", "mode"):
                    assert src.getchannel("A").tobytes() == frame.getchannel("A").tobytes()
                    assert not delta.crop((w//4, h//4, w*3//4, h*3//4)).getbbox(), name
                    assert bool(delta.getbbox()) == (states[i] not in ("normal", "unused", "disabled"))
                if role == "selection":
                    assert not delta.crop((w//3, h//3, w*2//3, h*2//3)).getbbox()
    assert expected == ledger["outputs"].keys() and len(expected) == 100
    assert len(changed) == 84
    if before:
        old = json.loads((before/MANIFEST).read_bytes())
        assert old["sha256"] == PREVIOUS
        assert patch.keys() == old["inputs"].keys()
        assert changed == {k for k in patch if old["inputs"][k] != patch[k]}
        assert symbols == 280
        print("All 280 symbol frames match their donors, including the shared Sets star. Utility glyph centers preserved.")
    print("100 stash/vendor control atlases verified. 84 Thin targets and 16 standalone sprites.")


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--before", type=Path)
    parser.add_argument("--base", type=Path)
    args = parser.parse_args()
    verify(args.root, args.before, args.base)
