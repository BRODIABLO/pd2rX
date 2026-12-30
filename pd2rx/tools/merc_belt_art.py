"""Cuts the mercenary belt's panel (ruffneckk-merc-belt/Belt) out of the inventory's own background: its frame, its
stone margin and 4x4 of its cells. Run after the inventory art changes: py -3.13 pd2rx/tools/merc_belt_art.py"""
import struct
from pathlib import Path

from PIL import Image

HD = Path(__file__).resolve().parents[2] / "files/data/hd/global/ui/panel"
SOURCE, OUT = "pd2r/inventory_background", "pd2rx/merc_belt"
GRID, CELLS, MARGIN = (93, 897), 4 * 98, 60  # the inventory grid's corner, the belt's 4 cells, the frame around them


def main() -> None:
    raw = (HD / f"{SOURCE}.sprite").read_bytes()
    w, h = struct.unpack_from("<II", raw, 8)
    art = Image.frombytes("RGBA", (w, h), raw[40:])
    size = CELLS + 2 * MARGIN
    out = Image.new("RGBA", (size, size))
    far, m = CELLS + MARGIN, MARGIN
    x, y = GRID
    for box, at in (((0, 0, m, m), (0, 0)), ((w - m, 0, w, m), (far, 0)),
                    ((0, h - m, m, h), (0, far)), ((w - m, h - m, w, h), (far, far)),
                    ((x, 0, x + CELLS, m), (m, 0)), ((x, h - m, x + CELLS, h), (m, far)),
                    ((0, 700, m, 700 + CELLS), (0, m)), ((w - m, 700, w, 700 + CELLS), (far, m)),
                    ((x, y, x + CELLS + 1, y + CELLS + 1), (m, m))):
        out.paste(art.crop(box), at)
    cells = (m, m, far + 1, far + 1)  # darker than the inventory's: every slot looks the same, open or closed
    out.paste(Image.blend(out.crop(cells), Image.new("RGBA", (CELLS + 1, CELLS + 1), (0, 0, 0, 255)), 0.7), cells)
    (HD / OUT).parent.mkdir(parents=True, exist_ok=True)
    for name, image in ((OUT, out), (f"{OUT}.lowend", out.resize((size // 2, size // 2), Image.LANCZOS))):
        head = bytearray(raw[:40])
        struct.pack_into("<HIII", head, 6, image.width, image.width, image.height, 0)
        struct.pack_into("<I", head, 32, len(image.tobytes()))
        (HD / f"{name}.sprite").write_bytes(bytes(head) + image.tobytes())


if __name__ == "__main__":
    main()
