"""Line widths in the game's text font, read from the font file the mod ships."""

import struct
from functools import lru_cache

FONT = "files/data/hd/ui/fonts/exocetblizzardot-medium.otf"
# At point size 30: pixels per em, pixels added to every character and to a space, from Skorbis Ingame Wiki (MIT,
# see NOTICE.md), and how much narrower than the game this sum comes out, measured in game.
EM, TRACKING, SPACE, NARROW, SIZE = 38.68, 0.74, 6.07, 0.93, 30


class Font:
    def __init__(self, path):
        data = path.read_bytes()
        tables = {}
        for i in range(struct.unpack_from(">H", data, 4)[0]):
            tag, _, offset, length = struct.unpack_from(">4sIII", data, 12 + 16 * i)
            tables[tag] = data[offset:offset + length]
        self.units = struct.unpack_from(">H", tables[b"head"], 18)[0]
        count = struct.unpack_from(">H", tables[b"hhea"], 34)[0]
        self.advances = [struct.unpack_from(">H", tables[b"hmtx"], 4 * i)[0] for i in range(count)]
        self.glyphs = _cmap(tables[b"cmap"])
        self.pens, self.wrapped = {}, {}  # {character: what it adds to a line}, {(text, width, size): lines}

    def advance(self, char):
        """In font units; a character the font lacks counts as wide as an "n"."""
        glyph = self.glyphs.get(ord(char)) or self.glyphs[ord("n")]
        return self.advances[min(glyph, len(self.advances) - 1)]

    def width(self, text, size):
        """The pixels the game needs for one line at `size`."""
        pens = self.pens
        for c in set(text).difference(pens):
            pens[c] = self.advance(c) / self.units * EM + TRACKING + (SPACE if c == " " else 0)
        pen = sum(map(pens.__getitem__, text))
        return pen * size / SIZE / NARROW

    def fit(self, text, width, size):
        """`size`, or the largest smaller one at which `text` fits in `width`."""
        while size > 1 and self.width(text, size) > width:
            size -= 1
        return size

    def wrap(self, text, width, size):
        """Lines that fit in `width`; a word wider than a line is cut."""
        known = self.wrapped.get((text, width, size))
        if known is None:
            known = self.wrapped[text, width, size] = self._wrap(text, width, size)
        return list(known)

    def _wrap(self, text, width, size):
        lines = [""]
        for word in text.split():
            joined = f"{lines[-1]} {word}".strip()
            if self.width(joined, size) <= width:
                lines[-1] = joined
                continue
            if lines[-1]:
                lines.append("")
            for char in word:
                if lines[-1] and self.width(lines[-1] + char, size) > width:
                    lines.append("")
                lines[-1] += char
        return lines


def _cmap(table):
    """{code point: glyph} from a Unicode subtable of format 4 or 12."""
    found = {}
    for i in range(struct.unpack_from(">H", table, 2)[0]):
        offset = struct.unpack_from(">I", table, 8 + 8 * i)[0]
        found.setdefault(struct.unpack_from(">H", table, offset)[0], offset)
    glyphs = {}
    if 12 in found:
        start = found[12]
        for i in range(struct.unpack_from(">I", table, start + 12)[0]):
            first, last, glyph = struct.unpack_from(">III", table, start + 16 + 12 * i)
            glyphs.update((code, glyph + code - first) for code in range(first, last + 1))
        return glyphs
    start = found[4]
    segments = struct.unpack_from(">H", table, start + 6)[0] // 2
    ends, starts = start + 14, start + 16 + 2 * segments
    deltas, ranges = starts + 2 * segments, starts + 4 * segments
    for i in range(segments):
        last = struct.unpack_from(">H", table, ends + 2 * i)[0]
        first = struct.unpack_from(">H", table, starts + 2 * i)[0]
        delta = struct.unpack_from(">H", table, deltas + 2 * i)[0]
        offset = struct.unpack_from(">H", table, ranges + 2 * i)[0]
        for code in range(first, min(last, 0xFFFE) + 1):
            glyph = code
            if offset:
                glyph = struct.unpack_from(">H", table, ranges + 2 * i + offset + 2 * (code - first))[0]
                if not glyph:
                    continue
            glyphs[code] = (glyph + delta) & 0xFFFF
    return glyphs


@lru_cache(maxsize=None)
def load(root):
    return Font(root / FONT)
