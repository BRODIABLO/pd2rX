"""HD inventory icons for pd2rX uniques (BRODIABLO/Diablo#1274), from pd2rx/art/unique-icons/<Name>.png.

Per PNG: the unique is the uniques.json key of the file name, lower case (Achilles_Strike.png -> achilles_strike).
The picture is fitted to its base item's inventory footprint (FOOTPRINT px per cell, the canvas D2R's HD inventory
art uses): scaled to fit if it is not already that size, keeping its proportions, and centred on a transparent canvas.
It is written as files/data/hd/global/ui/items/<weapon|armor|misc>/<folder>/pd2rx_<key>.sprite plus its .lowend twin,
<folder> being the one the unique's current art sits in, and the unique's normal, uber and ultra entries in
files/data/hd/items/uniques.json are pointed at it. uniques.json is edited in place, as text, so its layout stays PD2R's.
Rerunning is safe: the result is the same.

Needs Pillow and the toolkit (modkit). Run from the repository root: py -3 pd2rx/tools/make_unique_icons.py
Then: py -3 -m unittest pd2rx.tests.test_unique_icons, and add new sprites to pd2rx/customizations/unique-hd-icons.toml.
"""
from __future__ import annotations

import csv
import re
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / "pd2rx/art/unique-icons"
DATA = ROOT / "files/data"
EXCEL = DATA / "global/excel"
UNIQUES_JSON = DATA / "hd/items/uniques.json"
ITEMS_HD = DATA / "hd/global/ui/items"
FOOTPRINT = 98  # px per inventory cell
BASE_TABLES = {"weapons.txt": "weapon", "armor.txt": "armor", "misc.txt": "misc"}


def key_of(png: Path) -> str:
    return png.stem.lower()


def rows(table: str) -> list[dict[str, str]]:
    with open(EXCEL / table, encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def bases() -> dict[str, tuple[str, int, int]]:
    """Item code -> (HD category folder, inventory width, height)."""
    out = {}
    for table, category in BASE_TABLES.items():
        for r in rows(table):
            if r.get("code") and r.get("invwidth"):
                out[r["code"]] = (category, int(r["invwidth"]), int(r["invheight"]))
    return out


def unique_codes() -> dict[str, str]:
    """uniques.json key -> base item code, keyed the way the art's file names are (letters and digits only)."""
    return {re.sub(r"[^a-z0-9]", "", r["index"].lower()): r["code"] for r in rows("uniqueitems.txt") if r.get("index")}


def fit(img: Image.Image, width: int, height: int) -> Image.Image:
    img = img.convert("RGBA")
    if img.size == (width, height):
        return img
    s = min(width / img.width, height / img.height)
    img = img.resize((max(1, round(img.width * s)), max(1, round(img.height * s))), Image.LANCZOS)
    canvas = Image.new("RGBA", (width, height))
    canvas.paste(img, ((width - img.width) // 2, (height - img.height) // 2))
    return canvas


def entry_pattern(key: str) -> re.Pattern:
    return re.compile(r'("' + re.escape(key) + r'": \{\s*"normal": ")([^"]*)(")')


def plan() -> list[dict]:
    """One dict per PNG: key, png, category, folder, size, sprite path, asset value. Fails on any mismatch."""
    text = UNIQUES_JSON.read_text(encoding="utf-8-sig")
    codes, base = unique_codes(), bases()
    out, errors = [], []
    for png in sorted(ART.glob("*.png")):
        key = key_of(png)
        m = entry_pattern(key).search(text)
        code = codes.get(key.replace("_", ""))
        if not m or code not in base:
            errors.append(f"{png.name}: no uniques.json entry {key!r}" if not m else f"{png.name}: no base for {code!r}")
            continue
        category, cw, ch = base[code]
        folder = m.group(2).rsplit("/", 1)[0]
        asset = f"{folder}/pd2rx_{key}"
        out.append({"key": key, "png": png, "category": category, "size": (cw * FOOTPRINT, ch * FOOTPRINT),
                    "asset": asset, "sprite": ITEMS_HD / category / f"{asset}.sprite"})
    if errors:
        raise SystemExit("\n".join(errors))
    return out


def repoint(text: str, key: str, asset: str) -> str:
    start = re.search(r'"' + re.escape(key) + r'": \{', text)
    end = text.index("}", start.end())
    block = re.sub(r'("(?:normal|uber|ultra)": ")[^"]*(")', lambda m: m.group(1) + asset + m.group(2),
                   text[start.end():end])
    return text[:start.end()] + block + text[end:]


def main() -> None:
    sys.path.insert(0, str(ROOT / "tools"))
    import pd2_art
    images = pd2_art.modkit()[2]
    raw = UNIQUES_JSON.read_bytes()
    bom = raw.startswith(b"\xef\xbb\xbf")
    text = raw.decode("utf-8-sig")
    for item in plan():
        img = fit(Image.open(item["png"]), *item["size"])
        images.write_sprite(item["sprite"], (img.width, img.height, img.tobytes()))
        text = repoint(text, item["key"], item["asset"])
        print(f"{item['key']}: {item['size'][0]}x{item['size'][1]} -> {item['category']}/{item['asset']}")
    UNIQUES_JSON.write_bytes((b"\xef\xbb\xbf" if bom else b"") + text.encode("utf-8"))


if __name__ == "__main__":
    main()
