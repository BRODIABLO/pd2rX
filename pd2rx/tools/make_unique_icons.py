"""HD inventory icons for pd2rX uniques (BRODIABLO/Diablo#1274), from pd2rx/art/unique-icons/<Name>.png.

Per PNG: the unique is the uniques.json key of the file name, lower case (Achilles_Strike.png -> achilles_strike).
The picture is fitted to its base item's inventory footprint (FOOTPRINT px per cell, the canvas D2R's HD inventory
art uses): scaled to fit if it is not already that size, keeping its proportions, and centred on a transparent canvas.
It is written as files/data/hd/global/ui/items/<weapon|armor|misc>/<folder>/pd2rx_<key>.sprite plus its .lowend twin,
<folder> being the one the unique's current art sits in, and the unique's normal, uber and ultra entries in
files/data/hd/items/uniques.json are pointed at it. uniques.json is edited in place, as text, so its layout stays PD2R's.
The unique's Compendium cards (files/data/hd/global/ui/compendium/owned0_<*ID> and missing0_<*ID>, plus .lowend twins)
are redrawn with the same picture on the collection card frames, placed the way the Compendium's stash_pages.py placed
the base item art, so the stash shows the new icon too (BRODIABLO/Diablo#1274).
Rerunning is safe: the result is the same.

Needs Pillow, numpy, quicktex and the toolkit (modkit). Run from the repository root: py -3 pd2rx/tools/make_unique_icons.py
Then: py -3 -m unittest pd2rx.tests.test_unique_icons, and add new sprites to pd2rx/customizations/unique-hd-icons.toml.
"""
from __future__ import annotations

import csv
import re
import sys
from pathlib import Path

from PIL import Image, ImageEnhance, ImageOps

sys.path.insert(0, str(Path(__file__).resolve().parent))
from compress_sprites import compress_card  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / "pd2rx/art/unique-icons"
DATA = ROOT / "files/data"
EXCEL = DATA / "global/excel"
UNIQUES_JSON = DATA / "hd/items/uniques.json"
ITEMS_HD = DATA / "hd/global/ui/items"
FOOTPRINT = 98  # px per inventory cell
BASE_TABLES = {"weapons.txt": "weapon", "armor.txt": "armor", "misc.txt": "misc"}
COMPENDIUM = DATA / "hd/global/ui/compendium"
CARD_FRAMES = DATA / "hd/global/ui/panel/pd2rx/collection"
CARD_WIDTH, CARD_TOP, CARD_BOX = 408, 120, 226  # Compendium card width, item box top and height
SMALL_BASES = {"amu", "rin"}  # drawn in a 148 px box, as stash_pages.py does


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


def card_ids() -> dict[str, list[int]]:
    """Art key (letters and digits only) -> the uniqueitems *IDs that have a Compendium card."""
    out: dict[str, list[int]] = {}
    for r in rows("uniqueitems.txt"):
        if r.get("index") and r.get("*ID", "").isdigit() and all(
                (COMPENDIUM / f"{prefix}0_{r['*ID']}.sprite").exists() for prefix in ("owned", "missing")):
            out.setdefault(re.sub(r"[^a-z0-9]", "", r["index"].lower()), []).append(int(r["*ID"]))
    return out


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
    """One dict per PNG: key, png, category, size, asset, sprite path, small, card *IDs. Fails on any mismatch."""
    text = UNIQUES_JSON.read_text(encoding="utf-8-sig")
    codes, base, cards = unique_codes(), bases(), card_ids()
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
                    "asset": asset, "sprite": ITEMS_HD / category / f"{asset}.sprite",
                    "small": code in SMALL_BASES, "cards": cards.get(key.replace("_", ""), [])})
    if errors:
        raise SystemExit("\n".join(errors))
    return out


def repoint(text: str, key: str, asset: str) -> str:
    start = re.search(r'"' + re.escape(key) + r'": \{', text)
    end = text.index("}", start.end())
    block = re.sub(r'("(?:normal|uber|ultra)": ")[^"]*(")', lambda m: m.group(1) + asset + m.group(2),
                   text[start.end():end])
    return text[:start.end()] + block + text[end:]


def card_frame(images, name: str) -> Image.Image:
    img, frame_width, _ = images.read_sprite(CARD_FRAMES / f"{name}.sprite")
    width, height, data = img
    return Image.frombytes("RGBA", (width, height), data).crop((0, 0, frame_width, height))


def card_frames(images) -> dict[str, Image.Image]:
    """Card file suffix -> its frame: the HD frames and their own .lowend twins, which the other cards' twins use."""
    return {prefix + low: card_frame(images, frame + low)
            for prefix, frame in (("owned", "found"), ("missing", "missing")) for low in ("", ".lowend")}


def cards(icon: Image.Image, frames: dict[str, Image.Image], small: bool) -> dict[str, Image.Image]:
    """Card file suffix (owned, owned.lowend, missing, missing.lowend) -> the card for one icon.

    The item is laid out as stash_pages.py lays out item art; the .lowend card puts the half-size item on the
    frame's own .lowend twin, at half the HD position.
    """
    box = 148 if small else CARD_BOX
    ink = icon.convert("RGBA")
    ink = ink.crop(ink.getbbox())
    ink.thumbnail((box, box), Image.LANCZOS)
    grey = ImageEnhance.Brightness(ImageOps.grayscale(ink)).enhance(.55).convert("RGBA")
    grey.putalpha(ink.getchannel("A"))
    at = ((CARD_WIDTH - ink.width) // 2, CARD_TOP + (box - ink.height) // 2 + (CARD_BOX - box) // 2)
    out = {}
    for prefix, layer in (("owned", ink), ("missing", grey)):
        small_layer = layer.resize((max(1, layer.width // 2), max(1, layer.height // 2)), Image.LANCZOS)
        for low, art, where in (("", layer, at), (".lowend", small_layer, (at[0] // 2, at[1] // 2))):
            card = frames[prefix + low].copy()
            card.alpha_composite(art, where)
            out[prefix + low] = card
    return out


def card_path(suffix: str, card_id: int) -> Path:
    """owned.lowend, 485 -> compendium/owned0_485.lowend.sprite (category 0 is Uniques)."""
    prefix, _, low = suffix.partition(".")
    return COMPENDIUM / f"{prefix}0_{card_id}{'.' + low if low else ''}.sprite"


def write_card(images, path: Path, card: Image.Image) -> None:
    """Write one card as BC3, as every Compendium card is stored (pd2rx/tools/compress_sprites.py)."""
    images.write_sprite(path, (card.width, card.height, card.tobytes()), lowend=False)
    path.write_bytes(compress_card(path.read_bytes()))


def main() -> None:
    sys.path.insert(0, str(ROOT / "tools"))
    import pd2_art
    images = pd2_art.modkit()[2]
    raw = UNIQUES_JSON.read_bytes()
    bom = raw.startswith(b"\xef\xbb\xbf")
    text = raw.decode("utf-8-sig")
    frames = card_frames(images)
    for item in plan():
        img = fit(Image.open(item["png"]), *item["size"])
        images.write_sprite(item["sprite"], (img.width, img.height, img.tobytes()))
        text = repoint(text, item["key"], item["asset"])
        drawn = cards(img, frames, item["small"])
        for card_id in item["cards"]:
            for suffix, card in drawn.items():
                write_card(images, card_path(suffix, card_id), card)
        print(f"{item['key']}: {item['size'][0]}x{item['size'][1]} -> {item['category']}/{item['asset']}, "
              f"cards {item['cards']}")
    UNIQUES_JSON.write_bytes((b"\xef\xbb\xbf" if bom else b"") + text.encode("utf-8"))


if __name__ == "__main__":
    main()
