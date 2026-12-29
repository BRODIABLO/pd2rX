"""Build the Sacrifice Altar's Dark Cathedral background (BRODIABLO/Diablo#1936) from pd2rX's own panel art.

The Cube panel with its 4 x 4 grid replaced by the panel's own rock, and the inventory's amulet slot in the middle.
Run it from anywhere with D2R_TOOLKIT set; it writes the .sprite and its .lowend.sprite twin.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import pd2_art  # noqa: E402

PANEL = ROOT / "files/data/hd/global/ui/panel"
CUBE = PANEL / "horadric_cube/horadriccube_bg.sprite"
INVENTORY = PANEL / "pd2r/inventory_background.sprite"
OUT = PANEL / "pd2rx/cathedral/altar_bg.sprite"

# Cube art pixels: the grid inside its frame, and a stretch of the same panel's rock with no ornament on it.
GRID = (381, 536, 394, 393)  # x, y, width, height
ROCK = (100, 955)  # top left of the rock copied over the grid
# The inventory's 98 px amulet slot, taken with the dark around it, and the cell the layouts name.
SLOT = (718, 353)
CELL = (529, 683)
SIZE, MARGIN, FEATHER = 98, 6, 4


def compose(cube, inventory):
    """(width, height, rgba) of the altar background from the two modkit images."""
    cw, ch, cpx = cube
    iw, _, ipx = inventory
    out = bytearray(cpx)
    gx, gy, gw, gh = GRID
    for y in range(gh):
        for x in range(gw):
            shade = 0.6 + 0.4 * min(x, y, gw - 1 - x, gh - 1 - y, 12) / 12  # recessed under the frame
            src = ((ROCK[1] + y) * cw + ROCK[0] + x) * 4
            dst = ((gy + y) * cw + gx + x) * 4
            out[dst:dst + 3] = bytes(round(cpx[src + i] * shade) for i in range(3))
    side = SIZE + 2 * MARGIN
    for y in range(side):
        for x in range(side):
            alpha = min(min(x, y, side - 1 - x, side - 1 - y) + 1, FEATHER) / FEATHER
            src = ((SLOT[1] - MARGIN + y) * iw + SLOT[0] - MARGIN + x) * 4
            dst = ((CELL[1] - MARGIN + y) * cw + CELL[0] - MARGIN + x) * 4
            for i in range(3):
                out[dst + i] = round(ipx[src + i] * alpha + out[dst + i] * (1 - alpha))
    return cw, ch, bytes(out)


def main():
    images = pd2_art.modkit()[2]
    images.write_sprite(OUT, compose(images.read_sprite(CUBE)[0], images.read_sprite(INVENTORY)[0]))
    print(f"wrote {OUT.relative_to(ROOT)} and its lowend twin")


if __name__ == "__main__":
    main()
