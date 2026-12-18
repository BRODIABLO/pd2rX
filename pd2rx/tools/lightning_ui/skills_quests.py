"""Compile the pass 2 skill and quest assets from native-size layers.

Use --root for the lightning-ui worktree, --baseline for the extracted complete
UI kit and --out for a separate directory containing the worktree-relative files.
Set LIGHTNING_R2 to the extracted correction package (see r2.py).
"""
import argparse
import hashlib
import json
import re
import struct
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

from r2 import frame, panel, stone

UI = Path("files/data/hd/global/ui")
LAYOUT = Path("files/data/global/ui/layouts")
LOCAL = UI / "panel/pd2rx/lightning"
PAD = UI / "controller/panel/spells/v2"
SHEET = struct.Struct("<4sHH8I")
LANCZOS = Image.Resampling.LANCZOS
SIZES = ((1162, 1507), (1793, 1416))
QUEST_SIZES = ((1126, 1520), (1785, 1410))
BACKS = (LOCAL / "skill_frame", PAD / "centerpanelbg_skilltrees")
QUEST = (LOCAL / "quest_red", LOCAL / "pad_questlog_v2_questlogbg")
COVERS = (LOCAL / "quest_log_qlpanelcover", LOCAL / "pad_questlog_v2_questlog_panelcover")
TABS = ("quest_log_questlogtab", "pad_questlog_v2_questlogtab")
# Reviewed left-side source quadrant and baseline registration in 1024x1536
# donor pixels. A zero means the upper half. Opposite side uses the other half.
# The second coordinate excludes the unmarked end of that upper quadrant.
SOURCES = {
    "amazon-bow-crossbow": (0, 590),
    "amazon-javelin-spear": (0, 690),
    "amazon-passive-magic": (1, 600),
    "assassin-martial-arts": (0, 590),
    "assassin-shadow-disciplines": (1, 565),
    "assassin-traps": (0, 556),
    "barbarian-combat-masteries": (0, 560),
    "barbarian-combat-skills": (0, 502),
    "barbarian-warcries": (1, 512),
    "druid-elemental": (0, 565),
    "druid-shape-shifting": (0, 690),
    "druid-summoning": (1, 658),
    "necromancer-curses": (1, 520),
    "necromancer-poison-bone": (1, 582),
    "necromancer-summoning": (1, 575),
    "paladin-combat-skills": (1, 530),
    "paladin-defensive-auras": (1, 614),
    "paladin-offensive-auras": (1, 572),
    "sorceress-cold": (1, 570),
    "sorceress-fire": (0, 572),
    "sorceress-lightning": (0, 558),
    "warlock-chaos": (0, 595),
    "warlock-demon": (0, 580),
    "warlock-eldritch": (1, 645),
}


def native(raw):
    h = SHEET.unpack_from(raw)
    assert h[:2] == (b"SpA1", 31) and h[-1] in (0, 4)
    assert len(raw) == SHEET.size + 4 * h[3] * h[4]
    return h, Image.frombytes("RGBA", h[3:5], raw[SHEET.size:])


def variant(stem, low):
    return stem.with_suffix(".lowend.sprite" if low else ".sprite")


def half(image, size=None):
    return image.resize(size or tuple(n // 2 for n in image.size), LANCZOS)


def opacity(im, value):
    result = im.copy()
    result.putalpha(result.getchannel("A").point(lambda x: x * value))
    return result


def rule(width, scale=.42):
    # Use the top fine-trim rail without corners. Keep its central jewel.
    depth = round(16 * scale)
    trim = frame((width + 64, 64), scale)
    return trim.crop((32, 0, width + 32, depth))


@lru_cache(maxsize=4)
def tab(size, active):
    # Only a translucent local state over the parent panel's stone.
    surface = Image.new("RGBA", size, (160, 113, 56, 29) if active else (0, 0, 0, 88))
    surface.alpha_composite(opacity(frame(size, .36), 1 if active else .74))
    return surface


def skill_tabs(ctl, selected):
    surface = Image.new("RGBA", SIZES[ctl])
    for idx in range(4 if ctl else 3):
        x, y, w, h = (269 + 314*idx, 17, 313, 96) if ctl else (136 + 297*idx, 161, 294, 89)
        surface.alpha_composite(tab((w, h), idx == selected), (x, y))
    return surface


def jewel(top):
    # Native active-tab focus cue. Keep the original surrounding diamond
    # without carrying any of the old grey tab bands across to the new tab.
    a = np.asarray(top)
    ys, xs = np.where((a[:, :, 2].astype(int)-a[:, :, 0] > 70) & (a[:, :, 3] > 200))
    x, y = round(xs.mean()), round(ys.mean())
    radius = 14 if top.width > 700 else 7
    yy, xx = np.ogrid[:top.height, :top.width]
    mask = (abs(xx-x) + abs(yy-y) <= radius)
    result = Image.new("RGBA", top.size)
    result.paste(top, mask=Image.fromarray(mask))
    return result


def orient(name, side, part):
    # Only the downward details listed here change orientation. Do not
    # mirror an upright top source when registering it at the lower edge.
    if side and name == "barbarian-combat-masteries":
        # The foreground sword points down and the axe left. A quarter turn
        # of the crossing points both tips up, preserving their intersection.
        block = part.crop((0, 256, 512, 768)).transpose(Image.Transpose.ROTATE_270)
        part = Image.new("RGBA", part.size)
        part.paste(block, (0, 256))
    elif side and name == "barbarian-combat-skills":
        # Raise the downward slash inside its own bounds. Keep the contour
        # at the foot of the panel and the armored hand inside the frame.
        block = part.crop((0, 311, 512, 739)).transpose(Image.Transpose.FLIP_TOP_BOTTOM)
        part = Image.new("RGBA", part.size)
        part.paste(block, (0, 330))
    elif not side and name == "paladin-combat-skills":
        # Turn the hanging sword point up. Its open palm stays upright.
        grip = (4, 218, 117, 605)
        cut = part.crop(grip)
        mask = Image.new("L", cut.size)
        ImageDraw.Draw(mask).polygon([(33,0),(85,0),(84,98),(112,98),(112,132),
                                     (72,132),(65,387),(39,387),(39,132),(0,132),(0,98),(33,98)], 255)
        part.paste((0,0,0,0), grip, mask)
        part.paste(cut.transpose(Image.Transpose.FLIP_TOP_BOTTOM), (4, 162),
                   mask.transpose(Image.Transpose.FLIP_TOP_BOTTOM))
    elif side and name in ("warlock-eldritch", "paladin-defensive-auras", "sorceress-cold"):
        # The paired daggers, wing tips and hanging shards aim downward in
        # these upper sources. Keep their upward registration from pass 1.
        part = part.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    return part


def calibrated_art(img, mask, name):
    alpha = np.array(mask.convert("L"))
    # The engraving masks also contain low-confidence impressions of the
    # old material, especially Druid Elemental. Keep antialiased coverage
    # near real strokes only, without changing the actual engraving pixels.
    near = Image.fromarray((alpha >= 220).astype("uint8")).filter(ImageFilter.MaxFilter(9))
    alpha[(alpha < 90) | (np.asarray(near) == 0)] = 0
    assert img.size == mask.size == (1024, 1536)
    img.putalpha(Image.fromarray(alpha))
    left_row, end = SOURCES[name]
    for side in (0, 1):
        x = side * 512
        y = (left_row ^ side) * 768
        piece = img.crop((x, y, x+512, y+(768 if y else end)))
        piece = orient(name, side, piece)
        # Preserve the full approved 376:512 common scale and bottom inset.
        layer = Image.new("RGBA", (512,768))
        layer.paste(piece, (0, 768-piece.height))
        yield layer.resize((376, 564), LANCZOS)


class Compiler:
    def __init__(self, args):
        self.root, self.baseline = args.root, args.baseline
        self.out, self.proof = args.out, args.proof
        assert self.out.resolve() != self.root.resolve()
        self.hashes = {}
        for line in (self.baseline / "SHA256SUMS.txt").read_text(encoding="utf8").splitlines():
            digest, path = line.split("  ", 1)
            self.hashes[path] = digest
        self.variants = []
        self.files = {}
        if self.proof:
            self.proof.mkdir(exist_ok=True, parents=True)

    def source(self, path):
        data = (self.baseline / path).read_bytes()
        assert hashlib.sha256(data).hexdigest() == self.hashes[path], path
        return self.baseline / path

    @lru_cache(maxsize=24)
    def corners(self, name):
        art = self.source(f"finished-skills/art/backgrounds/{name}-underlay.png")
        mask = self.source(f"art/skills/masks/{name}-engraving-mask.png")
        return tuple(calibrated_art(Image.open(art).convert("RGBA"), Image.open(mask), name))

    def write(self, relative, art):
        # Retain every header field, frame stride and actual file spelling
        # from the current full-panel implementation.
        before = (self.root / relative).read_bytes()
        h, _ = native(before)
        assert h[3:5] == art.size and art.mode == "RGBA", relative
        target = self.out / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(before[:SHEET.size] + art.tobytes())
        new = target.read_bytes()
        assert native(new)[0] == h and new[SHEET.size:] == art.tobytes()
        self.files[relative.as_posix()] = hashlib.sha256(new).hexdigest()

    def preview(self, name, pic):
        if self.proof:
            out = pic.copy()
            out.thumbnail((770, 820), LANCZOS)
            out.save(self.proof / f"{name}.png")

    def skills(self):
        sources = json.loads(self.source("finished-skills/FINISHED-SKILL-ASSETS.json").read_bytes())
        mapping = json.loads(self.source("references/skills/MATERIAL-MIGRATION-MANIFEST.json").read_bytes())
        lookup = {(v["class"], v["variant"]): v for v in mapping["assets"]}
        bases, tabs = {}, {}
        for ctl in (False, True):
            full = panel(SIZES[ctl])
            if not ctl:
                full.alpha_composite(rule(full.width-32), (16, 139))
            for low in (False, True):
                bases[ctl, low] = base = half(full) if low else full
                self.write(variant(BACKS[ctl], low), base)
                for idx in range(3):
                    row = skill_tabs(ctl, idx)
                    tabs[ctl, low, idx] = half(row) if low else row
                if ctl:
                    # This is the dedicated skill alias, never the shared
                    # controller footer. Remove the dangling wings as well.
                    path = variant(PAD / "skillfooter", low)
                    _, old = native((self.root / path).read_bytes())
                    self.write(path, Image.new("RGBA", old.size))
                else:
                    bg = variant(UI / "spells/skill_trees/panel_skilltreebg", low)
                    assert native((self.root / bg).read_bytes())[1].getbbox() is None

        for spec in sources["assets"]:
            path = Path(spec["repository_target_hint"])
            if "skilltree" not in path.name or "underlay" in path.name:
                continue
            ctl, low = "controller" in path.parts, "lowend" in path.name
            scale = 2 if low else 1
            kind = ("controller" if ctl else "desktop") + ("-lowend" if low else "-hd")
            frames = lookup[spec["class_or_family"], kind]["frames"]
            source = self.source(spec["staged_path"]).read_bytes()
            assert hashlib.sha256(source).hexdigest() == spec["sha256"]
            header, fg = native(source)
            fw, count = header[2], header[6]
            assert count == 3 and fg.width == (fw+2)*3
            base = bases[ctl, low]
            w, h = base.size
            sheet = Image.new("RGBA", ((w+2)*3, h))
            ox, oy = (268//scale, 2//scale) if ctl else (132//scale, 160//scale)
            split = (128 if ctl else 110)//scale
            for row in frames:
                idx = row["frame"]
                assert idx == 3 - row["skill_page"]
                name = Path(row["artwork"]).stem.removesuffix("-underlay")
                x = idx*(fw+2)
                branch = fg.crop((x, 0, x+fw, fg.height))
                tile = tabs[ctl, low, idx].copy()
                tile.alpha_composite(jewel(branch.crop((0, 0, fw, split))), (ox, oy))
                for side, master in enumerate(self.corners(name)):
                    art = half(master) if low else master
                    tx = w - 19//scale - art.width if side else 19//scale
                    ty = h - 17//scale - art.height
                    tile.paste(art, (tx, ty))
                # Reuse each quality's own exact native glyph wells and
                # prerequisite graph. Do not resample them with the drawing.
                graph = branch.crop((0, split, fw, branch.height))
                tile.alpha_composite(graph, (ox, oy+split))
                actual = tile.crop((ox, oy+split, ox+fw, oy+branch.height))
                solid = graph.getchannel("A").point(lambda p: 255 if p == 255 else 0)
                assert ImageChops.multiply(ImageChops.difference(actual, graph).convert("RGB"),
                                           solid.convert("RGB")).getbbox() is None
                # Both parent and child previously contained the rule. There
                # must be no foreground in the gap or over the outer frame.
                band = (1326 if ctl else 1352)//scale
                assert tile.crop((396//scale, band-3, w-396//scale, band+12)).getbbox() is None
                assert tile.crop((0, h-16//scale, w, h)).getbbox() is None
                self.check_tabs(tile, ctl, scale)
                sheet.paste(tile, (idx*(w+2), 0))
                self.preview(f"{name}-{kind}", Image.alpha_composite(base, tile))
                self.variants.append((name, kind, idx, ox, oy, path.as_posix()))
            self.write(path, sheet)
        assert len(self.variants) == len({v[:2] for v in self.variants}) == 96
        assert {v[0] for v in self.variants} == SOURCES.keys()
        self.general_skills(bases)

    @staticmethod
    def check_tabs(tile, ctl, scale):
        # Ensure an uninterrupted lower rail on every inactive tab. A
        # filled tint beneath the trim cannot alone satisfy the threshold.
        for k in range(4 if ctl else 3):
            x, width, bottom = (269+314*k, 313, 113) if ctl else (136+297*k, 294, 250)
            bounds = ((x+7)//scale, (bottom-6)//scale, (x+width-7)//scale, bottom//scale)
            rail = np.asarray(tile.crop(bounds))
            assert (rail[:, :, 3].max(axis=0) > 90).all(), (ctl, scale, k)

    def general_skills(self, bases):
        # Keep General Skills' own native selected tab and its two live group
        # headings. Separators below the headings are unrelated to the footer.
        row = skill_tabs(True, 3)
        full = row.crop((19, 4, 1775, 1337))
        for y in (215, 720):
            full.alpha_composite(rule(full.width-8, .34), (4, y))
        for low in (False, True):
            path = variant(PAD / "skilltreeextra", low)
            _, orig = native((self.root / path).read_bytes())
            height = 64 if low else 126
            active = jewel(orig.crop((0, 0, orig.width, height)))
            img = half(full, orig.size) if low else full.copy()
            img.alpha_composite(active)
            assert img.getbbox()[3] < (1290 // (2 if low else 1))
            self.write(path, img)
            check = bases[True, low].copy()
            check.alpha_composite(img, (9, 2) if low else (19, 4))
            self.preview("general-lowend" if low else "general-hd", check)

    def quest_layers(self):
        """Recover only the original upright drawings, dropping baked grey trim."""
        name = "quest/art/quest-background-with-text-frame.png"
        art = Image.open(self.source(name)).convert("RGBA")
        assert art.size == (1117, 1433)
        r, _, b, _ = np.asarray(art).astype("int16").transpose(2, 0, 1)
        # Use the original Lightning conversion for the engravings alone.
        alpha = np.clip((r-b-3)*23, 0, 255)
        warm = np.clip(43+(r-55)*.48, 27, 69)
        rgb = np.stack([warm, warm*.929, warm*.837, alpha], axis=2)
        img = Image.fromarray(rgb.astype("uint8"))
        # Remove donor panel rules reaching into the two upper roses.
        img.paste(img.crop((0, 230, img.width, 231)), (0, 231))
        return tuple(img.crop(rect) for rect in (
            (23, 141, 161, 267), (956, 141, 1094, 267), (454, 208, 663, 231),
            (39, 868, 192, 1150), (939, 868, 1081, 1150),
        ))

    def quest_base(self, ctl):
        surface = panel(QUEST_SIZES[ctl])
        w, h = surface.size
        left, right, crest, monastery, path = self.quest_layers()
        # Leave the controller's top rail clear of its tab highlights.
        surface.alpha_composite(rule(w-32, .42), (16, 128 if ctl else 134))
        for dx, rose in ((20, left), (w-20-right.width, right)):
            surface.alpha_composite(rose, (dx, 135 if ctl else 148))
        surface.alpha_composite(crest, ((w-crest.width)//2, 219))
        surface.alpha_composite(rule(w-166, .23), (83, 242))

        # Native long description extends to y=1398 on a 1410 px pad panel.
        # The outer bottom rail closes that box. A second bottom edge here
        # would cross its last line. No extra backing under either text box.
        x0, y0, x1, y1 = (149, 830, 1649, h) if ctl else (175, 801, 948, 1368)
        border = frame((x1-x0, y1-y0), .38)
        if ctl:
            border = border.crop((0, 0, border.width, border.height-16))
        surface.alpha_composite(border, (x0, y0))
        surface.alpha_composite(rule(x1-x0-72, .32), (x0+36, 970 if ctl else 922))
        for side, layer in enumerate((monastery, path)):
            # The wider controller text box leaves narrower side margins.
            space = (w-x1 if side else x0)-23
            if layer.width > space:
                layer = layer.resize((space, round(layer.height*space/layer.width)), LANCZOS)
            x = x1+2 if side else x0-2-layer.width
            surface.alpha_composite(layer, (x, (y0+y1-layer.height)//2))
        return surface

    def control(self, stem, ctl=False, dialogue=False):
        # Atlas stride differs by one pixel on several native tab sheets.
        # Preserve padding, state order and per-quality silhouette.
        h, _ = native((self.root / variant(stem, False)).read_bytes())
        full = []
        for idx in range(h[6]):
            size = h[2], h[4]
            if dialogue:
                button = stone(size)
                # Normal, pressed, disabled, hovered.
                tint, mix, amount = ((32, 18, 1), (0, 118, .78),
                                     (8, 178, .34), (170, 55, 1))[idx]
                overlay = Image.new("RGBA", size, (tint, int(.76*tint), int(.44*tint), mix))
                button.alpha_composite(overlay)
                button.alpha_composite(opacity(frame(size, .51), amount))
            else:
                # Both native tabs have an alpha-shaped lower edge. Keep
                # the active indicator and its existing geometry.
                button = stone(size)
                highlight = Image.new("RGBA", size, (181, 130, 67, 49) if idx == 0 else (0, 0, 0, 100))
                button.alpha_composite(highlight)
                top = 14 if ctl else 0
                bottom = (104 if not idx else 94) if ctl else (69 if not idx else 64)
                trim = frame((size[0]-6, bottom-top), .37)
                button.alpha_composite(opacity(trim, 1 if not idx else .70), (3, top))
            full.append(button)
        for low in (False, True):
            p = variant(stem, low)
            hd, original = native((self.root / p).read_bytes())
            assert hd[6] == len(full)
            atlas = original.copy()
            for idx, high in enumerate(full):
                tile = half(high, (hd[2], hd[4])) if low else high
                atlas.paste(tile, (idx*hd[2], 0))
            mask = original.getchannel("A")
            if ctl:
                # Native y=4 would obscure the 16 px outer rail otherwise.
                mask.paste(0, (0, 0, atlas.width, 7 if low else 14))
            atlas.putalpha(mask)
            self.write(p, atlas)

    def quest_preview(self, ctl, low):
        # The act labels below are preview-only and rendered from the live
        # strings in the layout. No title, labels or instructions are baked.
        _, image = native((self.out / variant(QUEST[ctl], low)).read_bytes())
        tabsheet, tabs = native((self.out / variant(LOCAL / TABS[ctl], low)).read_bytes())
        scale = 2 if low else 1
        font = ImageFont.truetype(str(self.source("references/fonts/exocetblizzardot-medium.otf")),
                                  (38 if ctl else 34)//scale)
        for idx, label in enumerate(("I", "II", "III", "IV", "V")):
            selected = idx == 0
            x = (108+315*idx-18 if ctl else 75+203*idx-18)//scale
            y = (4 if ctl else 142)//scale
            fx = 0 if selected else tabsheet[2]
            image.alpha_composite(tabs.crop((fx, 0, fx+tabsheet[2], tabs.height)), (x, y))
            ImageDraw.Draw(image).text((x+tabsheet[2]//2, y+(57 if ctl else 34)//scale), label,
                                       font=font, fill="#ffc988" if selected else "#c3b99e", anchor="mm")
        if not ctl:
            header, sheet = native((self.out / variant(LOCAL/"dialogue_red", low)).read_bytes())
            image.alpha_composite(sheet.crop((0, 0, header[2], header[4])), (327//scale, 1402//scale))
        self.preview("quest-"+("pad" if ctl else "desktop")+("-lowend" if low else "-hd"), image)

    def quests(self):
        self.control(LOCAL / "dialogue_red", dialogue=True)
        for ctl in (False, True):
            for classic in ("", "_classic"):
                self.control(LOCAL / (TABS[ctl]+classic), ctl)
            canvas = self.quest_base(ctl)
            for low in (False, True):
                bg = half(canvas) if low else canvas
                self.write(variant(QUEST[ctl], low), bg)
                # Act IV has only three buttons. The cover underneath is a
                # registered sample from the same uninterrupted parent field.
                path = variant(COVERS[ctl], low)
                _, before = native((self.root / path).read_bytes())
                x, y = (337-18, 472) if ctl else (82-18, 496)
                if low:
                    x, y = x//2, y//2
                cut = bg.crop((x, y, x+before.width, y+before.height))
                cut.putalpha(before.getchannel("A"))
                self.write(path, cut)
                if self.proof:
                    self.quest_preview(ctl, low)

    def check_layouts(self):
        for ctl in (False, True):
            folder = self.root / LAYOUT / ("controller" if ctl else "")
            skill = (folder / "skillstreepanelhd.json").read_text(encoding="utf8")
            assert '"SkillCounter"' in skill and '"Tooltip"' in skill
            if ctl:
                assert "Spells/V2/SkillFooter" in skill and "MainPanelBG_FooterBar" not in skill
                assert '"CommonSkillsContainer"' in skill and '"ItemSkillsContainer"' in skill
            else:
                assert "lightning/skill_frame" in skill
                assert "@SkillTreeTooltipSkillChoicesRemaining" in skill
            for expansion in (False, True):
                layout = "questlogpanelexpansionhd.json" if expansion else "questlogpaneloriginalhd.json"
                content = (folder / layout).read_text(encoding="utf8")
                content = re.sub(r",\s*([}\]])", r"\1", content)
                widgets = {item["name"]: item for item in json.loads(content)["children"]}
                counts = [sum(x["type"] == "QuestLogButtonWidget" for x in widgets[f"Tab{i}"]["children"])
                          for i in range(4 + expansion)]
                assert counts == [6, 6, 6, 3] + ([6] if expansion else [])
                assert all(key in widgets for key in ("ShortDescription", "LongDescription"))
                if expansion:
                    assert widgets["Tabs"]["fields"]["textStrings"] == ["I", "II", "III", "IV", "V"]
                    assert widgets["Tabs"]["fields"]["activeFrames"] == [0]*5
                    assert widgets["Tabs"]["fields"]["inactiveFrames"] == [1]*5
                elif not ctl:
                    assert widgets["Tabs"]["fields"]["onSwitchTabMessage"] == "QuestLogPanelMessage:SelectTab"
                    assert widgets["Speech"]["fields"]["onClickMessage"] == "QuestLogPanelMessage:PlayDialogue"
                    assert widgets["LongDescription"]["fields"]["style"]["options"]["lineWrap"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("root", "baseline", "out", "proof"):
        parser.add_argument("--"+name, required=name != "proof", type=Path)
    compiler = Compiler(parser.parse_args())
    compiler.check_layouts()
    compiler.quests()
    compiler.skills()
    assert len(compiler.files) == 58
    if compiler.proof:
        receipt = {"files": compiler.files, "branches": compiler.variants, "runtime_tested": False}
        (compiler.proof / "receipt.json").write_text(json.dumps(receipt, indent=2)+"\n", encoding="utf8")
    print("Verified 96 skill variants, both General Skills pages and 4 Quest layouts offline.")


if __name__ == "__main__":
    main()
