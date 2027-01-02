"""The prose pages of pd2rX's own features, on the website and in game (BRODIABLO/Diablo#2078)."""

import copy
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import content, game, pd2r  # noqa: E402
from wiki.game import font, pages  # noqa: E402
from wiki.site import page as site_page  # noqa: E402
from wiki.site.page import Page  # noqa: E402

PAGE = """# The Title
<!-- evidence before -->
Read [[Other Page|the other one]], [[Runewords Nobody Built]] and [https://example.org/x the site]. <!-- evidence -->

## A table

| Name | Value |
|---|---|
| **One** | 1 < 2 | <!-- evidence in a row -->
<!-- evidence on its own
over two lines -->
- first
- second

### Smaller
1. step
"""


def walk(node):
    yield node
    for child in node.get("children", ()):
        yield from walk(child)


def setUpModule():
    global prose_topic, site_prose, game_prose, CONTENT, TOPIC
    from wiki.game.renderers import prose as game_prose
    from wiki.site import prose as site_prose
    from wiki.topics import pd2rx_features as prose_topic
    entries = content.load_corrections(ROOT / "pd2rx/wiki/corrections")
    CONTENT = content.build(ROOT, entries)[0]
    TOPIC = next(topic for topic in CONTENT["topics"] if topic["id"] == "pd2rx-features")


def sizes(widget):
    fields = widget["fields"]
    return fields.get("text/style", fields.get("style"))["pointSize"]


def sample():
    title, entries = prose_topic.parse(PAGE)
    links = {"Other Page": ["Other Page", "Other Page"]}
    for entry in entries:
        entry["links"] = prose_topic.linked(entry, links)
    return title, entries


def html(entries):
    page = Page("x", [])
    for entry in entries:
        site_prose.render(page, entry, None)
    return "".join(page.parts)


class Parse(unittest.TestCase):
    def test_sections_and_blocks_without_the_evidence_comments(self):
        title, entries = sample()
        self.assertEqual(title, "The Title")
        self.assertEqual([(e["name"], e["level"]) for e in entries], [("The Title", 0), ("A table", 2)])
        self.assertEqual([block["type"] for block in entries[1]["blocks"]], ["table", "ul", "h3", "ol"])
        self.assertEqual(entries[1]["blocks"][0]["rows"], [["Name", "Value"], ["**One**", "1 < 2"]])
        self.assertNotIn("evidence", json.dumps(entries))


class Topic(unittest.TestCase):
    def test_every_file_is_a_page_and_no_comment_reaches_the_content(self):
        files = {path.stem.replace("_", " ") for path in prose_topic.FOLDER.glob("*.md")}
        self.assertEqual({page["label"] for page in TOPIC["pages"]}, files)
        self.assertEqual(TOPIC["pages"][0]["id"], "mainpage")
        self.assertNotIn("<!--", json.dumps(TOPIC))

    def test_a_link_finds_the_pages_of_this_and_other_groups(self):
        found = {}
        for page in TOPIC["pages"]:
            for entry in page["entries"]:
                found.update(entry["links"])
        self.assertEqual(found["FAQ"], ["FAQ", "FAQ"])
        self.assertEqual(found["All Runewords"], ["All Runewords", "RWHelms"])
        self.assertEqual(found["RWHelms"], ["RWHelms", "RWHelms"])
        self.assertIsNone(found["All Topics"])


    def test_a_tree_without_the_prose_files_builds_with_no_pages(self):
        entries = content.load_corrections(ROOT / "pd2rx/wiki/corrections")
        with tempfile.TemporaryDirectory() as folder, mock.patch.object(prose_topic, "FOLDER", Path(folder)):
            topic = prose_topic.build(content.Context(ROOT, entries, None, None))
        self.assertEqual(topic["pages"], [])


class Covers(unittest.TestCase):
    def test_the_sorceress_soul_section_is_the_page_of_its_ten_tier_skills(self):
        page = next(p for p in TOPIC["pages"] if p["id"] == "Soul Shards and Beacon")
        entry = next(e for e in page["entries"] if e["name"] == "Sorceress Soul")
        self.assertEqual(entry.get("covers"), [f"Soul of the Sorceress [Tier {n}/10]" for n in range(1, 11)])


class AddedItems(unittest.TestCase):
    def test_every_item_pd2rx_adds_is_on_the_page_or_left_out_with_a_reason(self):
        listed = json.loads((ROOT / "pd2rx/tests/test_wiki_pd2rx_features_added_items.json").read_text(encoding="utf-8"))
        _title, entries = prose_topic.parse((prose_topic.FOLDER / "New_pd2rX_Items.md").read_text(encoding="utf-8"))
        shown = set()
        for entry in entries:
            for block in entry["blocks"]:
                if block["type"] == "h3":
                    shown.add(block["text"])
                shown.update(row[0] for row in block.get("rows", ()))
                shown.update(name for item in block.get("items", ()) for name in re.findall(r"^\*\*([^*]+)\*\*", item))
        excluded = listed["excluded"]
        missing = [f"{table}:{key} ({name})" for table, key, name in listed["items"]
                   if name not in shown and f"{table}:{key}" not in excluded]
        self.assertEqual(missing, [])
        keys = {f"{table}:{key}" for table, key, _name in listed["items"]}
        self.assertEqual([key for key, reason in excluded.items() if key not in keys or not reason], [])


# Every action pd2rX lists in Options > Controls. The last six are registered by prebuilt DLLs, so no source
# here names them: Stash Page Grid, Floating Damage, Auto Pickup and MapSense (three).
CONTROLS = ("A Darker Atmosphere: on / off", "Inspect pet", "Deposit Materials", "Toggle Floating Damage",
            "Auto Pickup Settings", "Toggle Reveal Map", "Toggle MapSense Settings", "MapSense Toggle Hide/Show Menu")


class Customization(unittest.TestCase):
    def test_the_page_names_every_controls_action_pd2rx_adds(self):
        text = re.sub(r"<!--.*?-->", "", (prose_topic.FOLDER / "Customization.md").read_text(encoding="utf-8"),
                      flags=re.DOTALL)
        section = text.split("## Options > Controls")[1].split("\n## ")[0]
        self.assertEqual([name for name in CONTROLS if name not in section], [])
        sources = [path.read_text(encoding="utf-8", errors="ignore") for path in (ROOT / "plugin").rglob("*.cpp") if "_deps" not in path.parts]
        registered = {name for source in sources if "ActionRegistration" in source
                      for name in re.findall(r'\.displayName\s*=\s*"([^"]+)"', source)}
        self.assertTrue(registered)
        self.assertEqual(sorted(registered - set(CONTROLS)), [])

    def test_the_mapsense_keys_are_the_ones_the_game_shows(self):
        def read(name):
            return (prose_topic.FOLDER / name).read_text(encoding="utf-8")

        cells = [re.sub(r"<!--.*?-->", "", line).split("|") for line in read("Customization.md").splitlines()
                 if line.startswith("|")]
        keys = {name: [row[3].strip() for row in cells if name in row[1]] for name in CONTROLS[-3:]}
        self.assertEqual(keys, {"Toggle Reveal Map": ["F11"], "Toggle MapSense Settings": ["None"],
                                "MapSense Toggle Hide/Show Menu": ["None"]})
        self.assertIn("Toggle Reveal Map is on F11", read("Maps_and_MapSense.md"))

    def test_the_page_names_every_settings_row_pd2rx_adds_and_is_linked(self):
        path = prose_topic.FOLDER / "Customization.md"
        self.assertTrue(path.exists())
        text = re.sub(r"<!--.*?-->", "", path.read_text(encoding="utf-8"), flags=re.DOTALL)
        layout = (ROOT / "files/data/global/ui/layouts/gameplayoptionspanelhd.json").read_text(encoding="utf-8-sig")
        rows = re.findall(r'"name"\s*:\s*"(?:core-ui/item_notes|ruffneckk-merc-belt/[a-z]+):text".*?'
                          r'"text"\s*:\s*"([^"]+)"', layout, flags=re.DOTALL)
        self.assertEqual(len(rows), 5)
        for label in rows:
            self.assertIn(label, text)
        front = next(page for page in TOPIC["pages"] if page["id"] == "mainpage")
        faq = next(page for page in TOPIC["pages"] if page["label"] == "FAQ")
        for page in (front, faq):
            links = {}
            for entry in page["entries"]:
                links.update(entry["links"])
            self.assertEqual(links.get("Customization"), ["Customization", "Customization"], page["label"])


class LinkLists(unittest.TestCase):
    def draw(self, text, links):
        column = pages.Column(font.load(ROOT))
        game_prose.link_grid(column, text, links)
        return column.font, column.children

    def test_every_label_fits_at_one_size_in_three_or_four_columns_over_the_page(self):
        for name in ("Main Page", "New pd2rX Items"):
            page = next(page for page in TOPIC["pages"] if page["label"] == name)
            lists = [(block["text"], entry["links"]) for entry in page["entries"] for block in entry["blocks"]
                     if block["type"] == "p" and game_prose.LINKS_ONLY.fullmatch(block["text"])]
            self.assertTrue(lists, name)
            for text, links in lists:
                face, children = self.draw(text, links)
                size = min(face.fit(target.rpartition("|")[2], pages.TEXT_WIDTH // 3 - 40, game_prose.SIZE)
                           for target in re.findall(r"\[\[([^\]]*)\]\]", text))
                self.assertEqual({sizes(child) for child in children}, {size}, text)  # full unless a label cannot be
                self.assertGreaterEqual(size, 27, text)
                rects = [child["fields"]["rect"] for child in children]
                columns = sorted({rect["x"] for rect in rects})
                self.assertLessEqual(len(columns), 4, text)
                for child, rect in zip(children, rects):
                    self.assertIn(rect["width"], (pages.TEXT_WIDTH // 3 - 20, pages.TEXT_WIDTH // 4 - 20))
                    self.assertLessEqual(rect["x"] + rect["width"], pages.TEXT_WIDTH + 10)
                    label = child["fields"].get("textString", child["fields"].get("text"))
                    self.assertLessEqual(face.width(label, size), rect["width"] - 20, label)

    def test_a_label_too_long_sets_one_size_for_its_list_down_to_a_floor(self):
        long = "All Unique Non-Weapons Here"
        face, children = self.draw(f"[[Short]] - [[{long}]]", {})
        used = {sizes(child) for child in children}
        self.assertEqual(len(used), 1)
        self.assertEqual(used.pop(), face.fit(long, pages.TEXT_WIDTH // 3 - 40, game_prose.SIZE))
        self.assertLess(face.fit(long, pages.TEXT_WIDTH // 3 - 40, game_prose.SIZE), game_prose.SIZE)
        _face, children = self.draw(f"[[Short]] - [[{long * 3}]]", {})
        self.assertEqual({sizes(child) for child in children}, {game_prose.LINK_FLOOR})


class Mark(unittest.TestCase):
    def test_only_the_sections_pd2rx_added_to_the_new_items_page_have_the_shared_new_mark(self):
        shown = copy.deepcopy(TOPIC)
        with mock.patch.object(pd2r, "compare"), mock.patch.object(pd2r, "reference"):
            pd2r.apply({"topics": [shown]}, ROOT)
        new = next(page for page in shown["pages"] if page["label"] == "New pd2rX Items")
        out = site_page.marked(html(new["entries"]))
        mark = ' <span class="pd2rx">[New in pd2rX]</span>'
        self.assertIn(f"<b>Beacon of Hope</b>{mark}", out)
        self.assertNotIn(f"Old Book{mark}", out)  # a section PD2R added
        column = game_prose.page(font.load(ROOT), shown, new)[3]
        text = " ".join(n["fields"].get("text", "") for child in column.children for n in walk(child))
        self.assertIn("Beacon of Hope [New in pd2rX] - ", text)
        self.assertNotIn("{{", text)
        others = [page["entries"] for page in shown["pages"] if page is not new]
        self.assertNotIn(pd2r.NEW, json.dumps(others))
        self.assertNotIn(pd2r.NEW, json.dumps(TOPIC))  # the content file stays bare


class Site(unittest.TestCase):
    def test_links_tables_and_an_unbuilt_page(self):
        out = html(sample()[1])
        self.assertIn('<a href="Other_Page.html">the other one</a>', out)
        self.assertIn('<span class="no" title="Not built yet">Runewords Nobody Built</span>', out)
        self.assertNotIn("Nobody_Built.html", out)
        self.assertIn('<a href="https://example.org/x">the site</a>', out)
        self.assertIn("<th>Name</th>", out)
        self.assertIn("<td><b>One</b></td><td>1 &lt; 2</td>", out)
        self.assertIn('<h2 id="A_table">', out)
        self.assertIn("<ol><li>step</li></ol>", out)


    def test_only_the_main_page_hides_its_contents_box(self):
        front, other = TOPIC["pages"][0]["entries"], TOPIC["pages"][1]["entries"]
        self.assertIn(".toc{display:none}", site_prose.key(front))
        self.assertNotIn(".toc{display:none}", site_prose.key(other))
        self.assertNotIn(".toc{display:none}", site_prose.key(front + other))


class ItemFiltering(unittest.TestCase):
    def test_the_main_page_entry_opens_the_loot_filter_page_on_the_website_and_in_game(self):
        front = TOPIC["pages"][0]
        self.assertIn('<a href="Loot_Filter.html">Item Filtering</a>', html(front["entries"]))
        column = game_prose.page(font.load(ROOT), TOPIC, front)[3]
        opened = [n["fields"]["onClickMessage"] for child in column.children for n in walk(child)
                  if n["type"] == "ButtonWidget"
                  and "Item Filtering" in (n["fields"].get("textString"), n["fields"].get("text"))]
        self.assertEqual(opened, ["PanelManager:OpenPanel:pd2rx-wiki/LootFilter"])


class Game(unittest.TestCase):
    def test_buttons_only_to_built_pages_and_text_without_markup(self):
        title, entries = sample()
        entries[0]["blocks"].append({"type": "p", "text": "[[Other Page]] - [[Runewords Nobody Built]]"})
        entries[0]["links"] = prose_topic.linked(entries[0], {"Other Page": ["Other Page", "Other Page"]})
        column = game_prose.page(font.load(ROOT), TOPIC, {"title": title, "label": "x", "entries": entries})[3]
        nodes = [node for child in column.children for node in walk(child)]
        self.assertEqual([n["fields"]["onClickMessage"] for n in nodes if n["type"] == "ButtonWidget"],
                         ["PanelManager:OpenPanel:pd2rx-wiki/OtherPage"])
        text = " ".join(n["fields"].get("text", "") for n in nodes)
        for wanted in ("the other one", "Runewords Nobody Built", "https://example.org/x", "1. step", "- first"):
            self.assertIn(wanted, text)
        for markup in ("[[", "**", "<!--"):
            self.assertNotIn(markup, text)
        self.assertEqual([label for label, _ in column.marks], ["A table"])

    def test_a_page_without_sections_still_has_contents(self):
        entry = {"name": "Short", "level": 0, "links": {}, "blocks": [{"type": "p", "text": "One line."}]}
        column = game_prose.page(font.load(ROOT), TOPIC, {"title": "Short", "label": "Short", "entries": [entry]})[3]
        self.assertEqual([label for label, _ in column.marks], ["Short"])

    def test_table_cells_stay_in_the_page(self):
        long = "a cell with a good many words in it " * 6
        entry = {"name": "t", "level": 2, "links": {},
                 "blocks": [{"type": "table", "rows": [["A", "B", "C"], ["x", long, long]]}]}
        column = game_prose.page(font.load(ROOT), TOPIC, {"title": "t", "label": "t", "entries": [entry]})[3]
        rects = [c["fields"]["rect"] for c in column.children]
        self.assertTrue(all(r["x"] >= 0 and r["x"] + r["width"] <= pages.TEXT_WIDTH + 10 for r in rects))

    def test_every_page_fits_the_widget_budget(self):
        measure = font.load(ROOT)
        every = pages.pages(CONTENT, measure)
        for i, page in enumerate(every):
            count = game.widgets(pages.panel(measure, every, i, None))
            self.assertLessEqual(count, game.LIMIT, page.panel)


if __name__ == "__main__":
    unittest.main()
