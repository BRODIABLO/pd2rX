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
from wiki import content, game, menu  # noqa: E402
from wiki.game import art, font, pages  # noqa: E402

LAYOUTS = "global/ui/layouts"
LONG = "Adds a considerable amount of damage to every attack that the character makes " * 3


def setUpModule():
    global CONTENT
    entries = content.load_corrections(ROOT / "pd2rx/wiki/corrections")
    CONTENT = content.build(ROOT, entries)[0]


def long_text():
    """The built content with longer names, values and words than the mod has today, and the wiki's text."""
    changed = copy.deepcopy(CONTENT)
    runeword = changed["topics"][0]["pages"][0]["entries"][0]
    for topic in changed["topics"]:  # a sync may mark every section at once
        for page in topic["pages"]:
            for entry in page["entries"]:
                entry["checking"] = True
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


CLASSES = ("Amazon", "Assassin", "Barbarian", "Druid", "Necromancer", "Paladin", "Sorceress", "Warlock")
SECTIONS = 60


def planned():
    """A page for every entry the menu holds, three trees for each class, and SECTIONS sections on every page."""
    def topic(title, name, all_page=None):
        entries = [{"name": f"{name} {i}", "description": "short", "icon_frame": 0, "required_level": 1, "rows": [],
                    "synergies": []} for i in range(SECTIONS)]
        return {"title": title, "kind": "skills", "icons": CONTENT["topics"][1]["icons"],
                "pages": [{"id": name, "title": name, "label": name, "entries": entries}],
                **({"all_page": {"id": all_page}} if all_page else {})}
    classes = {f"All {name} Skills": name for name in CLASSES}
    topics = []
    for _title, entries in pages.MENU:
        for target, _label in entries:
            if target in classes:
                name = classes[target]
                topics += [topic(f"{name} - {name} Tree {i}", f"{name} Tree {i}", target) for i in range(3)]
            else:
                topics.append(topic(target, target))
    return {"topics": topics, "imported_text": True}


def named(panel, name):
    return next(node for node in walk(panel) if node["name"] == name)


def spot(node):
    r = node["fields"]["rect"]
    return r["x"], r["y"], r.get("width", pages.TAB_WIDTH), r.get("height", pages.TAB_HEIGHT)


def target_of(node):
    """(panel, section number or None) that a button opens, or None."""
    message = node["fields"].get("onClickMessage", "")
    if "OpenPanel:" not in message:
        return None
    page, _, number = message.split("OpenPanel:pd2rx-wiki/")[1].partition("/")
    return f"pd2rx-wiki/{page}", number or None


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
        self.assertEqual(len(panels), sum(len(page.get("game_split", [page])) for topic in CONTENT["topics"]
                                          for page in topic["pages"]))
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
                    text, size = fields["textString"], fields["text/style"]["pointSize"]
                    room = fields["rect"].get("width", pages.TAB_WIDTH)  # a tab takes its width from its art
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
            footer = [node["fields"] for node in named(panel, "Menu")["children"]
                      if node["type"] == "TextBoxWidget" and node["fields"]["rect"]["y"] > pages.HEIGHT - 450]
            self.assertEqual(" ".join(f["text"] for f in footer),
                             "Based on Skorbis Ingame Wiki (MIT), with work by Finkster and jeffjks "
                             "Text: PD2 Wiki, CC BY-SA 4.0", panel["name"])
            for fields in footer:
                self.assertGreaterEqual(fields["style"]["pointSize"], 28, fields["text"])
                self.assertEqual(fields["style"]["fontColor"], "$FontColorLightGold", fields["text"])
            _x, top, _width, height = spot(named(panel, "MenuView"))
            self.assertLess(top + height, min(f["rect"]["y"] for f in footer))

    def test_a_tree_too_large_for_one_panel_is_split_and_every_part_is_reached(self):
        """Martial Arts is two panels in game and one page in the content file (BRODIABLO/Diablo#2070)."""
        parts = [page for page in pages.pages(CONTENT, font.load(ROOT)) if page.target == "Martial Arts"]
        [whole] = [page for topic in CONTENT["topics"] for page in topic["pages"] if page["id"] == "Martial Arts"]
        self.assertEqual([page.label for page in parts], ["Charge-up Skills", "Finishing Moves"])
        self.assertEqual(sorted(label for page in parts for label, _top in page.column.marks),
                         sorted(entry["name"] for entry in whole["entries"]))
        counts = game.write(CONTENT, ROOT, self.data)
        first, second = (page.panel for page in parts)
        self.assertEqual(first, pages.slug("Martial Arts"))  # the id's panel, which links open
        for panel in (first, second):
            self.assertIn(panel, counts)
        trees = {panel["name"].split("/")[1]: {target_of(node)[0] for node in walk(named(panel, "MenuView"))
                                               if target_of(node)} for panel in self.panels()}
        self.assertIn(f"pd2rx-wiki/{second}", trees[first])
        self.assertIn(f"pd2rx-wiki/{first}", trees[second])

    def test_a_split_that_loses_a_section_stops_the_build(self):
        changed = copy.deepcopy(CONTENT)
        [whole] = [page for topic in changed["topics"] for page in topic["pages"] if page["id"] == "Martial Arts"]
        whole["game_split"]["Finishing Moves"].pop()
        with self.assertRaisesRegex(SystemExit, "Martial Arts"):
            pages.pages(changed, font.load(ROOT))

    def test_contents_are_listed_together_from_the_top(self):
        game.write(CONTENT, ROOT, self.data)
        for panel in self.panels():
            view = named(panel, "ContentsView")
            tops = [node["fields"]["rect"]["y"] for node in walk(view) if node["type"] == "TextBoxWidget"]
            self.assertTrue(tops, panel["name"])
            self.assertLessEqual(spot(view)[1] + tops[0], 160, panel["name"])
            buttons = [spot(node) for node in walk(view) if target_of(node)]
            self.assertEqual(tops, [y for _x, y, _w, _height in buttons], panel["name"])
            self.assertEqual(tops[1:], [y + height for _x, y, _w, height in buttons[:-1]], panel["name"])

    def test_a_long_contents_name_wraps_instead_of_shrinking(self):
        """No name is drawn under the smallest size or loses a character, and its button covers every line
        (BRODIABLO/Diablo#2249)."""
        names = ["Verdungo's Hearty Cord", "Blood Raven's Charge", "PD2 Resurrected, the port pd2rX builds on",
                 "Rainbow Facet (Lightning, Level Up) [New in pd2rX]", "W" * 60]
        changed = planned()
        for topic in changed["topics"]:
            for i, name in enumerate(names):
                topic["pages"][0]["entries"][i]["name"] = name
        measure = font.load(ROOT)
        for source in (CONTENT, long_text(), changed):
            game.write(source, ROOT, self.data)
            columns = {f"pd2rx-wiki/{page.panel}": page.column for page in pages.pages(source, measure)}
            for panel in self.panels():
                view = named(panel, "ContentsView")
                texts = [node for node in view["children"] if node["type"] == "TextBoxWidget"]
                buttons = [node for node in view["children"] if target_of(node)]
                marks = columns[panel["name"]].marks
                self.assertEqual((len(texts), len(buttons)), (len(marks), len(marks)), panel["name"])
                for (label, _y), text, button in zip(marks, texts, buttons):
                    fields, size = text["fields"], text["fields"]["style"]["pointSize"]
                    lines, (_x, top, _w, height) = fields["text"].split("\n"), spot(button)
                    self.assertGreaterEqual(size, pages.CONTENTS_SMALLEST, label)
                    self.assertEqual("".join("".join(lines).split()), "".join(pages.plain(label).split()))
                    self.assertTrue(all(measure.width(line, size) <= fields["rect"]["width"] for line in lines), label)
                    # the button holds every line, and the text box is tall enough for them
                    self.assertEqual(spot(text)[1], top, label)
                    self.assertGreaterEqual(fields["rect"]["height"], len(lines) * size * pages.PITCH, label)
                    self.assertLessEqual(fields["rect"]["height"], height, label)
                    if len(lines) > 1:
                        self.assertEqual(fields["style"]["alignment"]["v"], "top", label)
        self.assertEqual(pages.contents_lines(measure, "Nokozan Relic"), (["Nokozan Relic"], pages.CONTENTS_SIZE))
        self.assertEqual(pages.contents_lines(measure, names[0])[0], ["Verdungo's", "Hearty Cord"])

    def test_every_contents_entry_opens_its_section(self):
        """The way into a section is a marker as tall as the view, at the section's top (BRODIABLO/Diablo#2067)."""
        for source in (CONTENT, long_text()):
            game.write(source, ROOT, self.data)
            columns = {f"pd2rx-wiki/{page.panel}": page.column for page in pages.pages(source, font.load(ROOT))}
            for panel in self.panels():
                marks = columns[panel["name"]].marks
                buttons = [node for node in walk(named(panel, "ContentsView")) if target_of(node)]
                self.assertEqual([target_of(node) for node in buttons],
                                 [(panel["name"], str(i)) for i in range(len(marks))])
                view = named(panel, "ScrollView")
                self.assertEqual(view["fields"]["offViewSelectionOffset"], 0)
                end = max(y + height for _x, y, _w, height in
                          (spot(node) for node in view["children"] if node["type"] == "TextBoxWidget"))
                for i, (label, y) in enumerate(marks):
                    marker = view["children"][i]
                    self.assertEqual((marker["type"], marker["name"]), ("FocusableWidget", f"S{i}"))
                    # a marker below the text would add blank room to the page
                    self.assertEqual(spot(marker), (0, max(0, min(round(y), end - pages.VIEW)), pages.TEXT_WIDTH,
                                                    pages.VIEW), (panel["name"], label))

    def test_the_menu_and_contents_hold_every_planned_page(self):
        game.write(planned(), ROOT, self.data)
        panels = self.panels()
        self.assertEqual(len(panels), sum(len(entries) for _title, entries in pages.MENU) + 2 * len(CLASSES))
        for panel in panels:
            self.assertLessEqual(len(list(walk(panel))), 1000, panel["name"])
            names = [node["name"] for node in walk(panel) if node["type"].startswith("Scroll")]
            self.assertEqual(len(names), 6)
            self.assertEqual(len(set(names)), 6, "D2R finds a scroll view by its name")
            for name, kinds in (("MenuView", ("ButtonWidget", "ImageWidget")), ("ContentsView", ("ButtonWidget",)),
                                ("ContentsView", ("TextBoxWidget",))):
                view = named(panel, name)
                _x, top, width, height = spot(view)
                self.assertLessEqual(top + height, pages.HEIGHT - 20)
                rows = sorted((spot(node) for node in view["children"] if node["type"] in kinds), key=lambda r: r[1])
                self.assertGreater(len(rows), 9)
                for x, y, wide, _tall in rows:
                    self.assertTrue(0 <= x and x + wide <= width, (panel["name"], name, x, wide))
                for above, below in zip(rows, rows[1:]):
                    self.assertLessEqual(above[1] + above[3], below[1], (panel["name"], name))
            self.assertEqual(sum(1 for node in named(panel, "ContentsView")["children"] if target_of(node)), SECTIONS)

    def test_one_group_is_open_and_the_others_open_their_first_page(self):
        game.write(planned(), ROOT, self.data)
        first = {title: next(f"pd2rx-wiki/{pages.slug(name)}" for name in (
            "Amazon Tree 0" if entries[0][0] == "All Amazon Skills" else entries[0][0],))
            for title, entries in pages.MENU}
        for panel in self.panels():
            view = named(panel, "MenuView")
            heads = [node for node in view["children"] if node["name"].startswith("Head")]
            self.assertEqual([node["name"] for node in heads], [f"Head{title}" for title, _ in pages.MENU])
            opened = [node["name"][4:] for node in heads if node["type"] == "TextBoxWidget"]
            self.assertEqual(len(opened), 1, panel["name"])
            for node in heads:
                if node["name"][4:] != opened[0]:
                    self.assertEqual(target_of(node), (first[node["name"][4:]], None))
            tabs = [node for node in view["children"] if node["name"].startswith("Go") or node["name"] == "Active"]
            self.assertEqual(len(tabs), len(dict(pages.MENU)[opened[0]]))
            # the tab in view after an opening
            _x, y, _w, height = spot(named(panel, "Current"))
            _x, active, _w, tall = spot(named(panel, "Active"))
            self.assertEqual(y, active)
            self.assertGreaterEqual(height, tall)

    def test_a_class_lists_its_trees_only_when_it_is_current(self):
        game.write(planned(), ROOT, self.data)
        for panel in self.panels():
            trees = [target_of(node)[0] for node in named(panel, "MenuView")["children"]
                     if node["name"].startswith("Tree") and target_of(node)]
            name = panel["name"].split("/")[1]
            wanted = [f"pd2rx-wiki/{name[:-1]}{i}" for i in range(3)] if name[:-1].endswith("Tree") else []
            self.assertEqual(trees, [tree for tree in wanted if tree != panel["name"]], name)

    def test_the_menu_follows_the_wikis(self):
        text = (ROOT / "pd2rx/tests/fixtures/wiki/MediaWiki__Sidebar.wiki").read_text(encoding="utf-8")
        for group in menu.build(text.replace("\r\n", "\n")):
            ours = dict(pages.MENU)[group["title"]]
            theirs = [(entry["target"], entry["label"]) for entry in group["entries"]]
            self.assertEqual([entry for entry in ours if entry in theirs], theirs, group["title"])
        self.assertEqual(dict(pages.MENU)["pd2rX"][0][0], "New pd2rX Items")

    def test_a_page_without_a_place_in_the_menu_stops_the_build(self):
        changed = copy.deepcopy(CONTENT)
        changed["topics"][0]["pages"][0]["id"] = "Nowhere"
        with self.assertRaisesRegex(SystemExit, "Nowhere"):
            game.write(changed, ROOT, self.data)
        self.assertEqual(files(self.data), {})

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
        for panel in self.panels():
            targets = {target_of(node)[0] for node in walk(panel) if target_of(node)}
            self.assertLessEqual(targets, written, panel["name"])
            self.assertGreater(len(targets), 1, panel["name"])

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
