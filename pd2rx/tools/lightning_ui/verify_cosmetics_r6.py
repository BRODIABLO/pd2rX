"""Check the actual Core Rules Cosmetics dependencies before preparing a UI run.

ArtInstalled in plugin/core-rules/cosmetics/tab.cpp requires the generated
backdrop. The same install must supply its previews and panel accessories.
These are locally generated release inputs, outside the tracked UI artwork.
"""
import csv
from hashlib import sha256
from pathlib import Path
import struct

from verify_options import jsonc

HD = Path("hd/global/ui/panel/pd2r")
SD = Path("global/ui/panel")
TABLE = Path("global/excel/d2rloader/core-rules/cosmetics.txt")
LAYOUTS = Path("global/ui/layouts")
ALIAS = "panel/pd2rx/lightning/cosmetics_tab"


def required(data):
    """Follow the owning tools/cosmetics_art.py table and class expansion."""
    sheets = {"cosmetics_backdrop": (980, 784, 1), "cosmetics_tab": (300, 60, 3),
              "cosmetics_track": (36, 672, 1)}
    legacy = {SD/"pd2r"/f"cosmetics_{part}.dc6": 2 for part in ("card", "backdrop", "toggle")}
    with (data/TABLE).open(encoding="utf-8-sig", newline="") as handle:
        rows = list(csv.DictReader(handle, delimiter="\t"))
    assert {row["Category"] for row in rows} == {"portal", "footsteps", "aura"}
    for row in rows:
        preview = row["Preview"]
        if row["Effect"].startswith("data:"):
            # The unlocked animation is a stock Chronicle asset in the game.
            for suffix in ("asnpbdiw" if preview.endswith("_") else [""]):
                key = preview + suffix
                sheets["cosmetics_preview_"+key+"_locked"] = (210, 296, 1)
                legacy[SD/"chronicle/rewardanims"/("chroniclereward_"+key.removeprefix("chronicle_")+".dc6")] = 1
        else:
            name = "cosmetics_preview_"+preview
            sheets[name] = (210, 296, 48 if row["Effect"] else 1)
            if row["Requirement"]:
                sheets[name+"_locked"] = sheets[name]
    for key in sheets:
        if key.startswith("cosmetics_preview_"):
            legacy[SD/"pd2r"/(key+".dc6")] = 1
    for key, (width, height, frames) in sheets.items():
        for scale, ext in [(1, ".sprite"), (2, ".lowend.sprite")]:
            yield HD/(key+ext), (width//scale, height//scale, frames)
    yield from legacy.items()


def check_art(data):
    record = {}
    for rel, target in required(data):
        path = data/rel
        if not path.is_file():
            raise FileNotFoundError(f"Missing {rel}. Build the complete Cosmetics set using tools/cosmetics_art.py.")
        blob = path.read_bytes()
        if rel.suffix == ".sprite":
            magic, ver, fw, width, height, _, n, _, _, payload, fmt = struct.unpack_from("<4sHH8I", blob)
            assert (magic, ver, fw, height, n) == (b"SpA1", 31, *target), path
            assert width == fw*n and fmt == 4 and len(blob)-40 == payload == width*height*4, path
            assert any(blob[43::4]), path
            if n == 48:
                # At least two distinct frames. Never satisfy the tab with
                # a blank sprite or a still replicated across the atlas.
                frame = fw*4
                assert any(blob[offset:offset+frame] != blob[offset+frame:offset+2*frame]
                           for offset in range(40, len(blob), 4*width)), path
        else:
            assert struct.unpack_from("<6I", blob) == (6, 1, 0, 0xEEEEEEEE, 1, target), path
            offsets = struct.unpack_from(f"<{target}I", blob, 24)
            assert all(24+4*target <= start < len(blob)-32 for start in offsets), path
        record[rel.as_posix()] = sha256(blob).hexdigest()
    return record


def check_routing(data):
    base = jsonc(data/LAYOUTS/"playerinventoryoriginallayouthd.json")
    child = jsonc(data/LAYOUTS/"playerinventoryexpansionlayouthd.json")
    original = {o["name"]: o for o in base["children"]}
    expanded = {o["name"]: o for o in child["children"]}
    for name in ("title", "grid", "CosmeticsBackdrop"):
        assert name in expanded and name in original
    assert original["CosmeticsBackdrop"]["fields"]["filename"].lower().replace("\\", "/") == "panel/pd2r/cosmetics_backdrop"
    for page, left in [("Inventory", 262), ("Cosmetics", 592)]:
        for suffix in ("", "On"):
            name = "CosmeticsTab"+page+suffix
            assert not expanded[name].get("fields")
            assert original[name]["type"] == "ButtonWidget"
            f = original[name]["fields"]
            assert f["filename"] == ALIAS
            assert f["rect"] == {"x": left, "y": 70}
            assert f["onClickMessage"] == "PanelManager:OpenPanel:core-rules/Cosmetics/"+page
            states = tuple(f[key+"Frame"] for key in ("normal", "hovered", "pressed", "disabled"))
            assert states == ((2, 2, 2, 2) if suffix else (0, 1, 2, 0)), name
    for scale, ext in [(1, ".sprite"), (2, ".lowend.sprite")]:
        raw = (data/"hd/global/ui"/(ALIAS+ext)).read_bytes()
        fw, width, height, _, n = struct.unpack_from("<H4I", raw, 6)
        assert (fw, width, height, n) == (300//scale, 900//scale, 60//scale, 3)
        frames = [b"".join(raw[40+4*(width*y+i*fw):40+4*(width*y+(i+1)*fw)]
                           for y in range(height)) for i in range(n)]
        assert len(set(frames)) == 3
        assert all(min(frame[3::4]) >= 250 for frame in frames)
        assert sum(frames[0][::4]) < sum(frames[1][::4]) < sum(frames[2][::4])


def verify(root):
    data = Path(root)/"files/data"
    assets = check_art(data)
    check_routing(data)
    print(f"Cosmetics: {len(assets)} generated files, both tab routes and hover frames verified offline")
    return assets
