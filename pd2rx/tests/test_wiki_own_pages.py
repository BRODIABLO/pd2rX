"""Pages the PD2 wiki lacks: a Main Page of our own and prose topics without an "All" page (BRODIABLO/Diablo#2214)."""

import json
import sys
import tempfile
import types
import unittest
from html import escape
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
from wiki import content, game, site  # noqa: E402
from wiki.game import pages  # noqa: E402
from wiki.site import page as site_page, skills  # noqa: E402
from wiki.topics import druid_elemental  # noqa: E402

KIND = "ownpagestest"
MENU = [{"title": "Navigation", "entries": [{"target": "mainpage", "label": "Main Page"}]},
        {"title": "Info", "entries": [{"target": "FAQ", "label": "FAQ"}, {"target": "Credits", "label": "Credits"}]}]
SEEN = []  # the topic each in-game page was laid out with


def render(page, entry, icon):
    page.heading(2, entry["name"], entry=True)
    page.add(*(f'<a href="{page.files[target]}">{escape(target)}</a>' for target in entry.get("to", [])))


def lay_out(font, topic, page):
    SEEN.append(topic)
    column = pages.Column(font)
    column.line(10, column.y, 800, page["title"])
    return "Info", page["label"], page["title"], column


def setUpModule():
    fakes = {f"wiki.site.{KIND}": {"HEADING": 2, "key": lambda entries: "", "order": list, "render": render},
             f"wiki.game.renderers.{KIND}": {"page": lay_out}}
    patcher = mock.patch.dict(sys.modules)
    patcher.start()
    unittest.addModuleCleanup(patcher.stop)
    for name, members in fakes.items():
        module = sys.modules[name] = types.ModuleType(name)
        vars(module).update(members)


def page(name, *to, **more):
    return {"id": name, "title": name, "label": name, "wiki_page": None,
            "entries": [{"name": f"{name} section", "to": list(to)}], **more}


def built(*found, imported_intro=None, **topic):
    """A content dict of one prose topic."""
    if imported_intro:
        found[0]["imported_intro"] = imported_intro
    return {"topics": [{"title": "Info", "kind": KIND, "pages": list(found), **topic}],
            "imported_text": {"menu": MENU, "license": "CC BY-SA 4.0", "license_url": "https://example.test/by-sa",
                              "sources": {name: {"url": f"https://example.test/{name}", "revision": 7,
                                                 "changed": "2026-01-02"}
                                          for name in ("FAQ", content.MAIN_PAGE, content.MENU_PAGE)}}}


def website(*found, **more):
    return {name: data.decode("utf-8") for name, data in site.render(built(*found, **more), ROOT).items()}


class MainPage(unittest.TestCase):
    def test_a_topics_mainpage_is_the_front_page(self):
        files = website(page("mainpage", title="Welcome", label="Main Page"), page("FAQ"))
        self.assertNotIn("mainpage.html", files)
        self.assertIn("<h1>Welcome</h1>", files["index.html"])
        self.assertNotIn('class="home"', files["index.html"])
        self.assertIn('<a href="index.html">Main Page</a>', files["FAQ.html"])
        self.assertIn('["Welcome", "index.html"]', files["search.js"])

    def test_without_one_the_front_page_is_the_menu(self):
        files = website(page("FAQ"))
        self.assertIn('class="home"', files["index.html"])

    def test_the_in_game_button_opens_it(self):
        for found, panel in (((page("FAQ"), page("mainpage")), "mainpage"), ((page("FAQ"), page("Credits")), "FAQ")):
            with tempfile.TemporaryDirectory() as into:
                game.write(built(*found), ROOT, Path(into), button=True)
                pause = (Path(into) / "global/ui/layouts/pauselayouthd.json").read_text(encoding="utf-8-sig")
            self.assertIn(f"PanelManager:OpenPanel:pd2rx-wiki/{panel}\"", pause)


class OwnPages(unittest.TestCase):
    def test_a_page_the_wiki_lacks_has_no_wiki_tab_and_no_licence_line(self):
        html = website(page("FAQ"))["FAQ.html"]
        self.assertNotIn("PD2 Wiki Page", html)
        self.assertNotIn("are adapted", html)
        self.assertNotIn("available under", html)
        self.assertIn("Numbers come from pd2rX's game tables unless marked.", html)
        self.assertIn("not affiliated", html)

    def test_a_page_with_a_wiki_page_keeps_both(self):
        html = website(page("FAQ", wiki_page="FAQ"))["FAQ.html"]
        self.assertIn('<a href="https://example.test/FAQ">PD2 Wiki Page</a>', html)
        self.assertIn("revision 7, 2026-01-02). The adapted text is available under", html)

    def test_the_imported_text_needs_no_wiki_page(self):
        context = types.SimpleNamespace(checkout=".", pin="pin", page=lambda title: "")
        known = {content.MENU_PAGE: {}, content.MAIN_PAGE: {}}
        with mock.patch.object(content.source, "origins", return_value=known), \
                mock.patch.object(content.menu, "build", return_value=MENU):
            found = content.imported_text(context, built(page("FAQ"))["topics"])
        self.assertEqual(set(found["sources"]), set(known))


class Prose(unittest.TestCase):
    def test_an_all_page_without_pages_is_left_out(self):
        empty = built(page("FAQ"))
        empty["topics"].append({"title": "Info", "kind": KIND, "pages": [],
                                "all_page": {"id": "All Topics", "title": "All Topics", "sections": []}})
        empty["imported_text"]["menu"] = [{"title": "Info", "entries": [{"target": "All Topics", "label": "Every one"}]}]
        files = {name: data.decode("utf-8") for name, data in site.render(empty, ROOT).items()}
        self.assertNotIn("All_Topics.html", files)
        for name in ("index.html", "FAQ.html"):
            self.assertIn('<span class="no" title="Not built yet">Every one</span>', files[name])
        self.assertEqual([name for name, text in files.items() if "All_Topics.html" in text], [])

    def test_a_topic_without_an_all_page_lists_no_siblings(self):
        files = website(page("FAQ"), page("Credits"))
        self.assertEqual({name for name in files if name.endswith(".html")},
                         {"index.html", "FAQ.html", "Credits.html"})
        self.assertNotIn("This page lists all", files["FAQ.html"])
        self.assertNotIn("See also", files["FAQ.html"])

    def test_the_contents_stand_below_the_lead(self):
        intro = [{"heading": "About", "blocks": [{"depth": 0, "text": "text"}]}]
        html = website(page("FAQ", lead=True), imported_intro=intro)["FAQ.html"]
        self.assertLess(html.index('class="toc"'), html.index('<h2 id="About"'))
        self.assertLess(html.index("<h1>FAQ</h1>"), html.index('class="toc"'))

    def test_a_page_can_go_without_contents(self):
        self.assertNotIn('class="toc"', website(page("FAQ", toc=False))["FAQ.html"])

    def test_a_renderer_links_to_any_page(self):
        files = website(page("mainpage", "FAQ"), page("FAQ", "mainpage"))
        self.assertIn('<a href="FAQ.html">FAQ</a>', files["index.html"])
        self.assertIn('<a href="index.html">mainpage</a>', files["FAQ.html"])

    def test_an_in_game_renderer_gets_every_panel_to_link_to(self):
        content_ = built(page("FAQ"), page("Credits"))
        content_["topics"].append({"title": "Info", "kind": KIND, "all_page": {"id": "All Topics", "wiki_page": None},
                                   "pages": [page("Recipes"), page("Crafting")]})
        SEEN.clear()
        with mock.patch.object(pages, "MENU", (("Info", ()),)):
            pages.pages(content_, game.font.load(ROOT))
        self.assertEqual(SEEN[0]["links"], {"FAQ": "FAQ", "Credits": "Credits", "Recipes": "Recipes",
                                            "Crafting": "Crafting", "All Topics": "Recipes"})
        self.assertNotIn("links", content_["topics"][0])
        json.dumps(content_)  # nothing is written into the content


def skill(**more):
    return {"name": "Bolt", "icon_frame": 0, "description": "a bolt", "required_level": 1, "synergies": [],
            "corrections": [{"text": "It hits twice.", "why": "our own", "source": "pd2rx", "corrected": True}],
            "rows": [{"label": "Damage", "values": ["5", "6"]}], **more}


def texts(column):
    return [node["fields"]["text"] for node in column.children if "text" in node["fields"]]


class SkillPages(unittest.TestCase):
    def drawn(self, entry):
        found = site_page.Page("Skills", [])
        skills.render(found, entry, "icon.png")
        return "".join(found.parts)

    def in_game(self, entry, **more):
        return texts(pages.skill_page(game.font.load(ROOT), {"entries": [entry]}, "icons", **more))

    def test_our_explanations_show_where_the_wiki_has_no_section(self):
        self.assertIn("<p>It hits twice.</p>", self.drawn(skill()))
        self.assertNotIn("It hits twice.", self.drawn(skill(imported={})))
        self.assertNotIn("It hits twice.", " ".join(self.in_game(skill())))  # may hold wiki markup

    def test_a_row_of_our_own_can_start_at_hard_level_0(self):
        entry = skill(rows=[{"label": "Bonus", "start": 0, "values": ["5", "6"]}])
        self.assertIn("<th>Hard Level</th><th>0</th><th>1</th></tr>", self.drawn(entry))
        shown = self.in_game(entry)
        self.assertEqual(shown[shown.index("Hard Level") + 1:][:2], ["0", "1"])

    def test_an_in_game_page_can_go_without_the_color_key(self):
        self.assertIn("Green: corrected for pd2rX.", self.in_game(skill()))
        self.assertNotIn("Green: corrected for pd2rX.", self.in_game(skill(), color_key=False))

    def test_the_wiki_text_of_another_page_is_read_under_its_own_name(self):
        seen = []
        context = types.SimpleNamespace(
            corrected=lambda name, section, body: seen.append(name) or body, report={"differences": []},
            notes=lambda name, section, found: seen.append(name) or [],
            value_marks=lambda name, *more: seen.append(name) or {})
        druid_elemental.imported(context, skill(), "Required Skills: Spark\nA note.", page="Fire Spells")
        self.assertEqual(set(seen), {"Fire Spells"})


if __name__ == "__main__":
    unittest.main()
