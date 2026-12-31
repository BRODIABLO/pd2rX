"""The in-game wiki pages fit the screen, the game's limits and the build switch (BRODIABLO/Diablo#2065)."""

import copy
import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import content, game  # noqa: E402
from wiki.game import art, font, pages  # noqa: E402

LAYOUTS = "global/ui/layouts"
LONG = "Adds a considerable amount of damage to every attack that the character makes " * 3


def setUpModule():
    global CONTENT
    entries = content.load_corrections(ROOT / "pd2rx/wiki/corrections.json")
    CONTENT = content.build(ROOT, entries)[0]


def long_text():
    """The built content with longer names, values and words than the mod has today, and the wiki's text."""
    changed = copy.deepcopy(CONTENT)
    runeword = changed["topics"][0]["pages"][0]["entries"][0]
    runeword["name"] = LONG
    runeword["variants"][0]["lines"][0]["text"] = "Unbroken" * 30
    skill = changed["topics"][1]["pages"][0]["entries"][0]
    skill["name"] = LONG
    skill["rows"][0]["label"] = LONG
    skill["rows"][0]["values"] = ["1234567-1234567"] * 60
    # the shapes a build with the wiki checkout adds: notes, facts and grey rows
    changed["imported_text"] = True
    notes = [{"text": LONG, "corrected": False}, {"text": "Unbroken" * 30, "corrected": True}]
    runeword["imported"] = {"order": 0, "notes": notes}
    skill["imported"] = {
        "order": 0,
        "facts": [{"label": "Required Skills", "value": LONG}, {"label": LONG, "value": "Unbroken" * 30}],
        "rows": [{"label": LONG, "start": start, "values": ["1234567-1234567"] * 60} for start in (0, 1)],
        "synergies": [{"text": LONG}, {"text": "Unbroken" * 30}],
        "notes": notes,
    }
    return changed


def walk(node):
    yield node
    for child in node.get("children", ()):
        yield from walk(child)


def files(folder):
    """{name: hash}: a failed comparison of the sprites themselves would take minutes to print."""
    return {p.relative_to(folder).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in folder.rglob("*") if p.is_file()}


class Pages(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.data = Path(temporary.name)

    def panels(self):
        return [json.loads(p.read_text(encoding="utf-8"))
                for p in sorted((self.data / LAYOUTS / "pd2rx-wiki").glob("*.json"))]

    def test_every_page_stays_under_the_widget_limit(self):
        game.write(long_text(), ROOT, self.data)
        panels = self.panels()
        self.assertEqual(len(panels), sum(len(topic["pages"]) for topic in CONTENT["topics"]))
        for panel in panels:
            self.assertLessEqual(len(list(walk(panel))), 1000, panel["name"])

    def test_a_page_over_the_limit_stops_the_build(self):
        changed = copy.deepcopy(CONTENT)
        changed["topics"][0]["pages"][0]["entries"] *= 20
        with self.assertRaisesRegex(SystemExit, "over 1000 widgets"):
            game.write(changed, ROOT, self.data)
        self.assertEqual(files(self.data), {})

    def test_every_line_fits_its_box_in_the_game_font(self):
        game.write(long_text(), ROOT, self.data)
        measure = font.load(ROOT)
        wide = []
        for panel in self.panels():
            for node in walk(panel):
                fields = node["fields"]
                if node["type"] == "TextBoxWidget":
                    text, size, room = fields["text"], fields["style"]["pointSize"], fields["rect"]["width"]
                elif "textString" in fields:
                    text, size, room = fields["textString"], fields["text/style"]["pointSize"], pages.TAB_WIDTH
                else:
                    continue
                wide += [(panel["name"], line) for line in text.split("\n") if measure.width(line, size) > room]
        self.assertEqual(len(wide), 0, wide[:3])

    def test_the_font_is_the_games(self):
        measure = font.load(ROOT)
        self.assertEqual(measure.units, 1000)
        self.assertGreater(measure.width("WWWW", 30), 2 * measure.width("iiii", 30))
        self.assertAlmostEqual(measure.width("Wiki", 60), 2 * measure.width("Wiki", 30))

    def test_a_plain_synergy_line_stands_alone_and_corrections_are_not_printed(self):
        changed = copy.deepcopy(CONTENT)
        skill = changed["topics"][1]["pages"][0]["entries"][0]
        skill["synergies"] = [{"skill": "", "value": "", "effect": "A whole tooltip line", "source": "pd2rx"}]
        skill["corrections"] = [{"text": "{| class=wikitable", "why": "", "source": "pd2rx", "corrected": True}]
        game.write(changed, ROOT, self.data)
        lines = [line for panel in self.panels() for node in walk(panel)
                 for line in node["fields"].get("text", "").split("\n")]
        self.assertIn("A whole tooltip line", lines)
        self.assertEqual([line for line in lines if "{|" in line], [])

    def test_neighbouring_numbers_keep_a_gap(self):
        game.write(long_text(), ROOT, self.data)
        measure = font.load(ROOT)
        rows = {}
        for panel in self.panels():
            page = next(node for node in walk(panel) if node["name"] == "ScrollView")
            for node in walk(page):
                fields = node["fields"]
                if node["type"] == "TextBoxWidget" and fields["style"]["alignment"]["h"] == "center":
                    width = measure.width(fields["text"], fields["style"]["pointSize"])
                    middle = fields["rect"]["x"] + fields["rect"]["width"] / 2
                    rows.setdefault((panel["name"], fields["rect"]["y"]), []).append(
                        (middle - width / 2, middle + width / 2, fields["text"]))
        gaps = [(right[0] - left[1], left[2], right[2])
                for row in rows.values() for left, right in zip(sorted(row), sorted(row)[1:])]
        self.assertGreater(len(gaps), 100)
        # 18 layout units are 6 pixels at 720p
        self.assertEqual([gap for gap in gaps if gap[0] < 18][:3], [])

    def test_a_tilde_is_written_as_a_word(self):
        changed = long_text()
        runeword = changed["topics"][0]["pages"][0]["entries"][0]
        runeword["name"] = "Reach ~16 Yards"
        runeword["imported"]["notes"] = [{"text": "Lasts ~ 3 seconds", "corrected": False}]
        game.write(changed, ROOT, self.data)
        texts = " ".join(node["fields"].get("text", "") for panel in self.panels() for node in walk(panel))
        self.assertNotIn("~", texts)
        self.assertIn("Reach about 16 Yards", texts)
        self.assertIn("about 3 seconds", texts)

    def test_the_footer_is_large_light_and_complete(self):
        changed = copy.deepcopy(CONTENT)
        changed["imported_text"] = True
        game.write(changed, ROOT, self.data)
        for panel in self.panels():
            menu = next(node for node in walk(panel) if node["name"] == "Menu")
            footer = [node["fields"] for node in walk(menu)
                      if node["type"] == "TextBoxWidget" and node["fields"]["rect"]["y"] > pages.HEIGHT - 450]
            self.assertEqual(" ".join(f["text"] for f in footer),
                             "Based on Skorbis Ingame Wiki (MIT), with work by Finkster and jeffjks "
                             "Text: PD2 Wiki, CC BY-SA 4.0", panel["name"])
            for fields in footer:
                self.assertGreaterEqual(fields["style"]["pointSize"], 28, fields["text"])
                self.assertEqual(fields["style"]["fontColor"], "$FontColorLightGold", fields["text"])
            tabs = [node["fields"]["rect"]["y"] for node in walk(menu) if node["type"] == "ButtonWidget"]
            self.assertLess(max(tabs) + 70, min(f["rect"]["y"] for f in footer))

    def test_contents_are_listed_together_from_the_top(self):
        game.write(CONTENT, ROOT, self.data)
        for panel in self.panels():
            side = next(node for node in walk(panel) if node["name"] == "ContentsArea")
            tops = [node["fields"]["rect"]["y"] for node in walk(side) if node["type"] == "TextBoxWidget"][1:]
            self.assertTrue(tops, panel["name"])
            self.assertLessEqual(tops[0], 160, panel["name"])
            self.assertLessEqual(max((b - a for a, b in zip(tops, tops[1:])), default=0), 60, panel["name"])
            self.assertLess(tops[-1], pages.HEIGHT - 60, panel["name"])

    def test_frames_are_cut_from_the_shipped_stone_background(self):
        game.write(CONTENT, ROOT, self.data)
        width, height, stone = art.read((ROOT / art.BACKGROUND).read_bytes())

        def part(pixels, full, x, y, w=60, h=60):
            return b"".join(pixels[(row * full + x) * 4:(row * full + x + w) * 4] for row in range(y, y + h))

        for name, size in pages.FRAMES.items():
            found = art.read((self.data / game.ART / f"{name}.sprite").read_bytes())
            self.assertEqual(found[:2], size)
            w, h, pixels = found
            for x, y, at_x, at_y in ((0, 0, 0, 0), (w - 60, 0, width - 60, 0), (0, h - 60, 0, height - 60),
                                     (w - 60, h - 60, width - 60, height - 60)):
                self.assertTrue(part(pixels, w, x, y) == part(stone, width, at_x, at_y), (name, x, y))
            low = (self.data / game.ART / f"{name}.lowend.sprite").read_bytes()
            self.assertEqual(len(low), art.HEADER + (w // 2) * (h // 2) * 4)

    def test_the_button_is_there_only_when_asked(self):
        game.write(CONTENT, ROOT, self.data)
        self.assertEqual([name for name in game.PAUSE if (self.data / LAYOUTS / name).is_file()], [])

        game.write(CONTENT, ROOT, self.data, button=True)
        game.write(CONTENT, ROOT, self.data, button=True)
        for name in game.PAUSE:
            text = (self.data / LAYOUTS / name).read_text(encoding="utf-8-sig")
            self.assertEqual(text.count("OpenPanel:pd2rx-wiki/"), 1, name)
            panel = text.split("OpenPanel:pd2rx-wiki/")[1].split('"')[0]
            self.assertTrue((self.data / LAYOUTS / "pd2rx-wiki" / f"{panel.lower()}hd.json").is_file(), panel)

        game.write(CONTENT, ROOT, self.data)
        for name in game.PAUSE:
            self.assertEqual((self.data / LAYOUTS / name).read_bytes(),
                             (ROOT / "files/data" / LAYOUTS / name).read_bytes(), name)

    def test_every_menu_button_opens_a_page_that_is_written(self):
        game.write(CONTENT, ROOT, self.data)
        written = {panel["name"] for panel in self.panels()}
        targets = {node["fields"]["onClickMessage"].split("OpenPanel:")[1]
                   for panel in self.panels() for node in walk(panel)
                   if "OpenPanel:" in node["fields"].get("onClickMessage", "")}
        self.assertEqual(targets, written)

    def test_every_page_and_the_notice_credit_the_generator_and_the_work_in_it(self):
        game.write(CONTENT, ROOT, self.data)
        notice = (ROOT / "NOTICE.md").read_text(encoding="utf-8")
        for name in ("Skorbis", "Finkster", "jeffjks"):
            self.assertIn(name, notice)
            for panel in self.panels():
                texts = [node["fields"].get("text", "") for node in walk(panel)]
                self.assertTrue(any(name in text for text in texts), (panel["name"], name))

    def test_two_runs_give_identical_files(self):
        game.write(CONTENT, ROOT, self.data, button=True)
        first = files(self.data)
        game.write(CONTENT, ROOT, self.data, button=True)
        self.assertEqual(files(self.data), first)
        with tempfile.TemporaryDirectory() as other:
            game.write(copy.deepcopy(CONTENT), ROOT, Path(other), button=True)
            self.assertEqual(files(Path(other)), first)


if __name__ == "__main__":
    unittest.main()
