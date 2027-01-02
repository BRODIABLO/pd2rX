"""What the wiki notes as differing from PD2R (BRODIABLO/Diablo#2221), offline."""

import copy
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pd2rx" / "tools"))
import build_wiki  # noqa: E402
import item_database as db  # noqa: E402
from test_wiki_zones_monsters import CHECKOUT, HAS_TEXT  # noqa: E402
from wiki import content, game, pd2r, rules, site  # noqa: E402
from wiki.game import font, pages  # noqa: E402
from wiki.topics import recipes  # noqa: E402

FIXTURE = ROOT / "pd2rx/tests/fixtures/wiki/root"
TABLES = "files/data/global/excel"


def built(*entries):
    return {"topics": [{"id": "t", "pages": [{"id": "P", "entries": copy.deepcopy(list(entries))}]}]}


def compared(ours, theirs):
    """The entries of `ours` after the comparison with `theirs`."""
    return pd2r.compare(built(*ours), built(*theirs))["topics"][0]["pages"][0]["entries"]


def variant(*texts, types=("Helm",)):
    return {"types": list(types), "excluded": [], "lines": [{"text": x, "source": "pd2rx"} for x in texts]}


def texts(entry):
    return [line["text"] for line in entry["variants"][0]["lines"]]


class Tables(unittest.TestCase):
    """A checkout with two commits: the first is PD2R's, the working tree is ours."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        shutil.copytree(FIXTURE, self.root, dirs_exist_ok=True)
        for args in (["init", "-q"], ["config", "core.autocrlf", "false"], ["add", "."],
                     ["-c", "user.name=t", "-c", "user.email=t@example.org", "commit", "-q", "-m", "PD2R"]):
            self.git(*args)
        (self.root / "pd2rx").mkdir()
        (self.root / pd2r.REGISTER).write_text(f'upstream = "{self.git("rev-parse", "HEAD")}"\n', encoding="utf-8")
        self.runes = (self.root / TABLES / "runes.txt").read_bytes()
        on = mock.patch.object(pd2r, "MARKS", True)
        on.start()
        self.addCleanup(on.stop)

    def git(self, *args):
        return subprocess.run(["git", "-C", str(self.root), *args], capture_output=True, text=True,
                              check=True).stdout.strip()

    def build(self, runes):
        (self.root / TABLES / "runes.txt").write_bytes(runes)
        return pd2r.apply(content.build(self.root, [])[0], self.root)

    def runewords(self, runes):
        found = {}
        for topic in self.build(runes)["topics"]:
            for page in topic["pages"] if topic["id"] == "runewords" else []:
                found.update({entry["name"]: entry for entry in page["entries"]})
        return found

    def test_a_changed_value_shows_pd2rs_and_a_value_set_back_shows_nothing(self):
        changed = self.runes.replace(b"str\t5\t9", b"str\t6\t9")
        self.assertIn("+[7-10] to Strength{{pd2r:+[6-10] to Strength}}", db.dump(self.runewords(changed)))
        back = self.build(self.runes)["topics"]  # a written page's own marks follow no table
        self.assertNotIn("{{", db.dump([topic for topic in back if topic["kind"] != "prose"]))

    def test_a_new_row_is_marked_on_the_entry_and_not_in_its_name(self):
        row = self.runes.splitlines(keepends=True)[1].replace(b"Sample", b"Another")
        found = self.runewords(self.runes + row)
        self.assertEqual({name: entry.get("pd2r_new", False) for name, entry in found.items()},
                         {"Sample": False, "Another": True})
        self.assertNotIn("{{", db.dump(found))

    def test_nothing_is_noted_while_the_switch_is_off(self):
        with mock.patch.object(pd2r, "MARKS", False):
            found = db.dump(self.build(self.runes.replace(b"str\t5\t9", b"str\t6\t9")))
        self.assertNotIn("{{", found)
        self.assertNotIn("pd2r_", found)


    def test_a_tree_without_the_register_builds_with_no_marks(self):
        (self.root / pd2r.REGISTER).unlink()
        self.assertNotIn("pd2r_", db.dump(self.build(self.runes)))


def website(**entries):
    """{file name: text} of a site of one recipe page per keyword, each with those entries."""
    topic = {"id": "t", "kind": "recipes", "title": "T",
             "pages": [{"id": name, "title": name, "label": name, "entries": found} for name, found in entries.items()]}
    front = {"url": "u", "revision": 1, "changed": "d"}  # what the site's own front page names as its source
    imported = {"menu": [], "sources": {"Main Page": front, "MediaWiki:Sidebar": front}, "license": "L",
                "license_url": "u"}
    files = site.render({"imported_text": imported, "topics": [topic]}, ROOT)
    return {name: data.decode("utf-8") for name, data in files.items()}


def recipe(name, *rows, **fields):
    return {"name": name, "covers": [], "lines": [], "corrections": [],
            "tables": [{"title": "Sockets", "head": ["Item", "Result"], "rows": list(rows)}], **fields}


class Website(unittest.TestCase):
    def test_tokens_become_words_and_none_is_left_in_any_file(self):
        rows = [["Gem" + pd2r.NEW, "3 Sockets" + pd2r.was("2 &amp; 1")]]
        found = website(Marked=[recipe("R", *rows, pd2r_new=True, pd2r_removed=["Cube"])])
        page = found["Marked.html"]
        self.assertIn('Gem <span class="pd2rx">[New in pd2rX]</span>', page)
        self.assertIn('3 Sockets <span class="pd2rx">[Changed in pd2rX - PD2R: 2 &amp;amp; 1]</span>', page)
        self.assertIn('R <span class="pd2rx">[New in pd2rX]</span></h2>', page)
        self.assertIn('<span class="pd2rx">[Changed in pd2rX]</span> PD2R also has: Cube', page)
        for name, text in found.items():
            self.assertNotIn("{{", text, name)

    def test_a_page_with_a_mark_explains_it_once_and_another_not_at_all(self):
        rows = [["Gem" + pd2r.NEW, "a" + pd2r.was("b")], ["Orb" + pd2r.NEW, "c"]]
        found = website(Marked=[recipe("R", *rows), recipe("S", *rows)], Plain=[recipe("P", ["Gem", "a"])])
        self.assertEqual(found["Marked.html"].count("compare this page with PD2R"), 1)
        self.assertNotIn("compare this page with PD2R", found["Plain.html"])

    def test_the_in_game_pages_are_marked_too(self):
        with tempfile.TemporaryDirectory() as folder, mock.patch.object(pd2r, "apply") as apply, \
                mock.patch.object(build_wiki.game, "write", return_value={"p": 1}):
            build_wiki.main(["game", f"{folder}/out", "--root", str(FIXTURE), "--into", f"{folder}/data"])
        apply.assert_called_once()


class InGame(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.font = font.load(ROOT)
        cls.content = content.build(FIXTURE, [])[0]

    def panel(self, source, page_id):
        """(the page's panel, every text on it)"""
        every = pages.pages(source, self.font)
        index = next(i for i, page in enumerate(every) if page.target == page_id)
        panel = pages.panel(self.font, every, index, None)
        texts, todo = [], [panel]
        while todo:
            node = todo.pop()
            todo += node.get("children", [])
            texts += [node["fields"][k] for k in ("text", "textString") if node.get("fields", {}).get(k)]
        return panel, texts

    def marked(self):
        """The fixture's content with marks on its first skill; (content, page id, entry, row)."""
        source = copy.deepcopy(self.content)
        topic = next(t for t in source["topics"] if t["kind"] == "skills")
        page = topic["pages"][0]
        entry = page["entries"][0]
        row = next(r for r in entry["rows"] if r.get("start", 1) == 1)
        row["values"] = [value + pd2r.was("99") for value in row["values"]]
        row["pd2r_changed"] = True
        entry.update(pd2r_new=True, pd2r_removed=["Old Line"], rules=["Lasts longer." + pd2r.NEW])
        page["rules"] = ["Page rule." + pd2r.was("none")]
        return source, page["id"], entry, row

    def test_a_marked_cell_is_a_star_with_a_footnote_and_costs_at_most_two_widgets(self):
        source, page_id, entry, row = self.marked()
        plain = game.widgets(self.panel(self.content, page_id)[0])
        panel, texts = self.panel(source, page_id)
        said = "\n".join(texts).replace("\n", " ")
        value = pd2r.plain(row["values"][0])
        self.assertIn(f"{value}*", texts)
        self.assertIn(f"{row['label']}*", texts)
        self.assertIn(f"* {row['label']} - PD2R: level 1: 99", said)
        self.assertIn(f"{entry['name']} [New in pd2rX]", said)
        self.assertIn("Lasts longer. [New in pd2rX]", said)
        self.assertIn("Old Line", said)
        self.assertIn("Page rule. [Changed in pd2rX - PD2R: none]", said)
        self.assertLessEqual(game.widgets(panel) - plain, 2)
        self.assertNotIn("{{", said)

    def test_a_new_table_row_is_marked_in_its_first_cell_and_not_on_the_group_heading(self):
        entries = [{"name": "Ring", "row": ["Ring", "5"], "group": "Group", "head": [["Item", 1], ["Value", 1]],
                    "notes": [], "first": True, "pd2r_new": True},
                   {"name": "Amulet", "row": ["Amulet", "6"], "last": True, "pd2r_new": True}]
        topic = {"id": "New Items", "title": "Made Up", "kind": "tables",
                 "pages": [{"id": "New Items", "title": "Made Up", "label": "Made Up", "entries": entries}]}
        source = {**self.content, "topics": [topic]}
        said = "\n".join(self.panel(source, "New Items")[1]).replace("\n", " ")
        self.assertIn("Ring [New in pd2rX]", said)
        self.assertIn("Amulet [New in pd2rX]", said)
        from wiki.site import tables
        page = site.Page("Made Up", [])
        site.entries(page, tables, topic["pages"][0], {})
        html = "".join(page.parts)
        self.assertIn(f"<td>Ring{pd2r.NEW}</td>", html)
        self.assertIn(f"<td>Amulet{pd2r.NEW}</td>", html)
        self.assertIn('<h3 id="Group">Group</h3>', html)

    def test_a_new_item_and_a_new_item_of_a_set_are_marked_on_their_cards(self):
        def block(title, **more):
            return {"title": title, "meta": [], "lines": ["+1 Line"], "bonuses": [], **more}

        entries = [{"name": "Beacon", "blocks": [block("Beacon")], "pd2r_new": True},
                   {"name": "Set", "blocks": [block("Old Ring"), block("New Ring", pd2r_new=True)]},
                   {"name": "New Set", "blocks": [block("Cap"), block("Belt")], "pd2r_new": True}]
        topic = {"id": "Items", "title": "Made Up", "kind": "items",
                 "pages": [{"id": "Helms", "title": "Made Up", "label": "Made Up", "entries": entries}]}
        said = self.panel({**self.content, "topics": [topic]}, "Helms")[1]
        for name in ("Beacon", "New Ring", "New Set"):
            self.assertIn(f"{name} [New in pd2rX]", said)
        for name in ("Old Ring", "Set", "Cap", "Belt"):
            self.assertIn(name, said)
        from wiki.site import items
        page = site.Page("Made Up", [])
        site.entries(page, items, topic["pages"][0], {})
        html = "".join(page.parts)
        self.assertIn(f"<b>New Ring</b>{pd2r.NEW}", html)
        self.assertEqual(html.count(pd2r.NEW), 3)

    def test_an_item_box_and_a_table_row_keep_both_the_pd2r_mark_and_the_next_release_mark(self):
        from wiki.site import items, tables
        block = {"title": "Ring", "meta": [], "lines": ["+2 Line"], "bonuses": [], "pd2r_new": True,
                 "released": {"lines": [[0, "+1 Line"]]}}
        shown = site.Page("Made Up", [])
        items.render(shown, {"name": "Set", "blocks": [block]}, "icon.png")
        html = "".join(shown.parts)
        self.assertIn(f"<b>Ring</b>{pd2r.NEW}", html)
        self.assertIn("released: +1 Line", html)
        row = {"group": "G", "row": ["Orb", "5"], "released_row": [None, "4"], "pd2r_new": True}
        shown = site.Page("Made Up", [])
        tables.render(shown, row, "icon.png")
        html = "".join(shown.parts)
        self.assertIn(f"<td>Orb{pd2r.NEW}</td>", html)
        self.assertIn('released: 4</span></td>', html)

    def test_blocks_of_text_lists_and_grids_are_compared(self):
        def entry(density, count, *more):
            grid = {"type": "grid", "rows": [["Zone", "Density"], ["Moor", density], ["Cave", "3"], *more]}
            blocks = [{"type": "p", "text": "Fixed."}, {"type": "h3", "text": "Zones"}, grid,
                      {"type": "ul", "items": [f"There are {count} groups.", "Deep [[Cave]]"], "levels": [1, 2]}]
            return {"name": "Act 1", "title": "Act 1", "level": 2, "blocks": blocks, "links": {"Cave": ["P", "Cave"]}}

        theirs = entry("520", "4")
        self.assertEqual(compared([theirs], [theirs]), [theirs])
        [ours] = compared([entry("598", "5", ["Den", "7"])], [theirs])
        grid, items = ours["blocks"][2], ours["blocks"][3]["items"]
        self.assertEqual(grid["rows"][1:], [["Moor", "598" + pd2r.was("520")], ["Cave", "3"], ["Den" + pd2r.NEW, "7"]])
        self.assertEqual(items, ["There are 5 groups." + pd2r.was("There are 4 groups."), "Deep [[Cave]]"])
        self.assertEqual((ours["blocks"][0], ours["links"]), (theirs["blocks"][0], theirs["links"]))

    def test_a_marked_grid_cell_is_a_star_in_game_with_one_note(self):
        from wiki.game.renderers import zones_monsters
        rows, note = zones_monsters.starred([["Zone", "Density"], ["Moor", "598" + pd2r.was("520")],
                                             ["Den" + pd2r.NEW, "7"]])
        self.assertEqual(rows[1:], [["Moor", "598*"], ["Den*", "7"]])
        self.assertEqual(note, "* Moor: Density in PD2R: 520; Den: new in pd2rX")

    def test_a_new_fixed_line_of_a_skill_is_marked(self):
        source = copy.deepcopy(self.content)
        topic = next(t for t in source["topics"] if t["kind"] == "skills")
        page = topic["pages"][0]
        entry = page["entries"][0]
        entry["fixed"] = [{"label": "Made Up", "value": "5", "pd2r_new": True}]
        said = "\n".join(self.panel(source, page["id"])[1]).replace("\n", " ")
        self.assertIn("Made Up: 5 [New in pd2rX]", said)
        from wiki.site import skills
        shown = site.Page("Made Up", [])
        skills.render(shown, entry, "icon.png")
        self.assertIn(f"<li><b>Made Up:</b> 5{pd2r.NEW}</li>", "".join(shown.parts))

    def test_a_page_explains_the_mark_once_and_one_without_marks_not_at_all(self):
        source, page_id, _, _ = self.marked()
        self.assertEqual("\n".join(self.panel(source, page_id)[1]).count("compared with PD2R"), 1)
        self.assertNotIn("compared with PD2R", "\n".join(self.panel(self.content, page_id)[1]))

    def test_recipe_cells_and_runeword_facts_are_said_in_words(self):
        source = copy.deepcopy(self.content)
        topic = next(t for t in source["topics"] if t["kind"] == "runewords")
        page = topic["pages"][0]
        page["entries"][0]["pd2r_facts"] = {"required_level": 7}
        page["entries"][0]["variants"][0]["pd2r_new"] = True
        said = " ".join(self.panel(source, page["id"])[1]).replace("\n", " ")
        self.assertIn("[Changed in pd2rX - PD2R: 7]", said)
        self.assertIn("[New in pd2rX]", said)
        found = {"name": "R", "tables": [{"title": "", "head": ["Item", "Result"], "pd2r_new": True,
                                          "rows": [["Gem" + pd2r.NEW, ["a", "b" + pd2r.was("c")]]]}]}
        source["topics"] = [{"id": "recipes", "title": "Recipes", "kind": "recipes", "pages": [
            {"id": "Recipes", "title": "Recipes", "label": "Recipes", "entries": [found]}]}]
        said = " ".join(self.panel(source, "Recipes")[1]).replace("\n", " ")
        for words_ in ("Item [New in pd2rX]", "Gem [New in pd2rX]", "b [Changed in pd2rX - PD2R: c]"):
            self.assertIn(words_, said)


class PotionNames(unittest.TestCase):
    def test_a_throwing_potion_reads_the_same_however_its_item_is_named(self):
        for name in ("3", "Fulminating Potion"):
            gen = mock.Mock(bases={"tpfs": {"name": "TPot Fire Small"}}, base_name=mock.Mock(return_value=name))
            self.assertEqual(recipes.word(gen, "tpfs"), "Small Fire Throwing Potion")


class Entries(unittest.TestCase):
    def test_wording_alone_is_no_difference(self):
        ours = [{"name": "A", "variants": [variant("Increases Speed 5%")]}]
        theirs = [{"name": "A", "variants": [variant("Increases Speed by 5%")]}]
        self.assertEqual(compared(ours, theirs), ours)

    def test_our_own_written_pages_are_not_compared(self):
        entry = {"name": "", "level": 0, "links": {}, "blocks": [{"type": "ul", "items": ["a"]}]}
        content_ = {"topics": [{"id": "t", "kind": "prose", "pages": [{"id": "P", "entries": [entry]}]}]}
        found = pd2r.compare(copy.deepcopy(content_), copy.deepcopy(content_))
        self.assertEqual(found, content_)

    def test_an_added_line_is_new_and_a_line_only_pd2r_has_is_listed(self):
        both = variant("+5 to Strength", "Cannot Be Frozen")
        [added] = compared([{"name": "A", "variants": [both]}], [{"name": "A", "variants": [variant("+5 to Strength")]}])
        self.assertEqual(texts(added), ["+5 to Strength", "Cannot Be Frozen{{pd2rx:new}}"])
        [gone] = compared([{"name": "A", "variants": [variant("+5 to Strength")]}], [{"name": "A", "variants": [both]}])
        self.assertEqual(texts(gone), ["+5 to Strength"])
        self.assertEqual(gone["pd2r_removed"], ["Cannot Be Frozen"])

    def test_entry_and_variant_values_that_are_no_text_are_facts(self):
        ours = {"name": "A", "required_level": 9, "runes": ["El"], "variants": [variant("x", types=("Helm", "Axe"))]}
        theirs = dict(ours, required_level=11, runes=["Eld"], variants=[variant("x")])
        [found] = compared([ours], [theirs])
        self.assertEqual(found["pd2r_facts"], {"required_level": 11, "runes": ["Eld"]})
        self.assertEqual(found["variants"][0]["pd2r_types"], [{"types": ["Helm"], "excluded": []}])
        self.assertEqual(found["required_level"], 9)

    def test_skill_rows_and_synergies(self):
        def skill(values, effect, *more):
            return {"name": "S", "skill_id": 1, "rows": [{"label": "Mana", "values": values}, *more],
                    "synergies": [{"skill": "Bolt", "value": "1", "effect": effect}]}

        [found] = compared([skill(["1", "3"], "+5% Damage", {"label": "Radius", "values": ["2"]})],
                           [skill(["1", "2"], "+4% Damage")])
        mana, radius = found["rows"]
        self.assertEqual((mana["label"], mana["values"], mana["pd2r_changed"]), ("Mana", ["1", "3{{pd2r:2}}"], True))
        self.assertEqual((radius["values"], radius["pd2r_new"]), (["2"], True))
        self.assertEqual(found["synergies"][0]["effect"], "+5% Damage{{pd2r:+4% Damage}}")

    def test_the_cells_of_one_row_pair_by_their_column(self):
        [found] = compared([{"name": "S", "row": ["S", "20", "10"]}], [{"name": "S", "row": ["S", "25", "20"]}])
        self.assertEqual(found["row"], ["S", "20{{pd2r:25}}", "10{{pd2r:20}}"])

    def test_the_note_of_a_skin_pd2r_lacks_is_new(self):
        def item(**fields):
            notes = [{"text": "A special Alternate skin."}, {"text": "Rare."}]
            return {"name": "A", "imported": {"notes": notes}, **fields}

        [found] = compared([item(alt_skin=True)], [item()])
        self.assertEqual([n["text"] for n in found["imported"]["notes"]],
                         ["A special Alternate skin.{{pd2rx:new}}", "Rare."])
        self.assertNotIn("pd2r_facts", found)
        self.assertEqual(compared([item(alt_skin=True)], [item(alt_skin=True)]), [item(alt_skin=True)])

    def test_table_cells_new_rows_and_removed_rows(self):
        def recipes(*rows):
            return {"name": "R", "covers": [], "lines": ["7"],
                    "tables": [{"title": "", "head": ["Item", "Result"], "rows": list(rows)}]}

        [found] = compared([recipes([["Gem", "Key"], "3 Sockets"], ["Orb", ["Ring", "Ethereal"]])],
                           [recipes([["Gem", "Key"], "2 Sockets"], ["Cube", "Belt"])])
        rows = found["tables"][0]["rows"]
        self.assertEqual(rows[0], [["Gem", "Key"], "3 Sockets{{pd2r:2 Sockets}}"])
        self.assertEqual(rows[1], ["Orb{{pd2rx:new}}", ["Ring", "Ethereal"]])
        self.assertEqual(found["pd2r_removed"], ["Cube"])
        self.assertEqual(found["lines"], ["7"])

    def test_entries_of_one_name_pair_in_order_and_a_key_goes_before_the_name(self):
        ours = [{"name": "A", "description": "1"}, {"name": "A", "description": "3"},
                {"name": "New name", "key": "k", "description": "1"}]
        theirs = [{"name": "A", "description": "1"}, {"name": "A", "description": "2"},
                  {"name": "Old name", "key": "k", "description": "1"}]
        found = compared(ours, theirs)
        self.assertEqual([e["description"] for e in found], ["1", "3{{pd2r:2}}", "1"])
        self.assertFalse(any(e.get("pd2r_new") for e in found))

NEW_RULE = '[[wiki]]\npage = "P"\nsection = "Lore"\nmark = "new"\ntext = "Click a <shard>."\n'
CHANGED_RULE = '[[wiki]]\npage = "P"\nsection = ""\nmark = "changed"\ntext = "Refused."\npd2r = "accepted"\n'


class Rules(unittest.TestCase):
    """The players' words about pd2rX's changes, in the register's `[[wiki]]` tables."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        (self.root / "pd2rx/customizations").mkdir(parents=True)

    def register(self, name, text):
        (self.root / "pd2rx/customizations" / name).write_text(text, encoding="utf-8")
        return f"pd2rx/customizations/{name}"

    def built(self):
        return built({"name": "Lore"}, {"name": "Nadir"})

    def test_rules_are_noted_on_their_entry_and_on_the_pages_lead(self):
        self.register("a.toml", NEW_RULE + CHANGED_RULE)
        content_file = self.built()
        self.assertEqual(rules.apply(content_file, self.root), [])
        [page] = content_file["topics"][0]["pages"]
        self.assertEqual(page["rules"], ["Refused.{{pd2r:accepted}}"])
        self.assertEqual(page["entries"][0]["rules"], ["Click a <shard>.{{pd2rx:new}}"])
        self.assertNotIn("rules", page["entries"][1])

    def test_an_unknown_section_stops_the_build_and_an_unbuilt_page_is_listed(self):
        self.register("a.toml", NEW_RULE.replace('"Lore"', '"Loer"'))
        with self.assertRaisesRegex(SystemExit, "a.toml: P has no section 'Loer'"):
            rules.apply(self.built(), self.root)
        self.register("a.toml", NEW_RULE.replace('"P"', '"Later"'))
        self.assertEqual(rules.apply(self.built(), self.root), ["a.toml: Later / Lore"])

    def test_a_changed_register_file_needs_a_wiki_table_or_a_reason(self):
        silent = self.register("silent.toml", '[[change]]\nid = "x"\n')
        said = [self.register("rule.toml", NEW_RULE), self.register("skip.toml", '[[wiki]]\nskip = "CI only"\n')]
        others = ["pd2rx/customizations/deleted.toml", "pd2rx/customizations.toml", "a.cpp"]
        found = rules.problems(self.root, self.built(), [silent, *said, *others])
        self.assertEqual(len(found), 1, found)
        self.assertIn("silent.toml", found[0])

    def test_a_table_that_is_not_complete_or_names_no_section_is_a_problem(self):
        for text, wrong in ((CHANGED_RULE.replace('pd2r = "accepted"\n', ""), "pd2r"),
                            (NEW_RULE.replace('"new"', '"newer"'), "mark"),
                            (NEW_RULE.replace("Click a", "Click \u2014 a"), "hyphen"),
                            ('[[wiki]]\nskip = ""\n', "skip"),
                            (NEW_RULE.replace('"Lore"', '"Loer"'), "no section")):
            path = self.register("a.toml", text)
            found = rules.problems(self.root, self.built(), [path])
            self.assertEqual(len(found), 1, found)
            self.assertIn(wrong, found[0])
            with self.assertRaises(SystemExit):
                rules.apply(self.built(), self.root)

    def test_the_website_prints_rules_under_their_heading(self):
        self.register("a.toml", NEW_RULE.replace('"Lore"', '"R"') + CHANGED_RULE)
        front = {"url": "u", "revision": 1, "changed": "d"}
        content_file = {"imported_text": {"menu": [], "sources": {"Main Page": front, "MediaWiki:Sidebar": front},
                                          "license": "L", "license_url": "u"},
                        "topics": [{"id": "t", "kind": "recipes", "title": "T", "pages": [
                            {"id": "P", "title": "P", "label": "P", "entries": [recipe("R")]}]}]}
        rules.apply(content_file, self.root)
        html = site.render(content_file, ROOT)["P.html"].decode("utf-8")
        self.assertRegex(html, r'R</h2><p>Click a &lt;shard&gt;\. <span class="pd2rx">\[New in pd2rX\]</span></p>')
        self.assertIn('<p>Refused. <span class="pd2rx">[Changed in pd2rX - PD2R: accepted]</span></p>', html)
        self.assertLess(html.index("Refused."), html.index("Click a"))
        self.assertEqual(html.count(site.page.EXPLAINED), 1)


class Register(unittest.TestCase):
    def test_every_wiki_table_of_the_checkout_is_complete_and_names_a_section(self):
        content_file = content.build(ROOT, [])[0]
        rules.apply(content_file, ROOT)
        self.assertTrue(any(e.get("rules") for t in content_file["topics"] for p in t["pages"] for e in p["entries"]))


@unittest.skipUnless(HAS_TEXT, "needs the pinned pd2rX-wiki checkout")
class BuiltPages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.web, cls.data = Path(temp.name, "web"), Path(temp.name, "data")
        wiki = ["--wiki", str(CHECKOUT)]
        with mock.patch("builtins.print"):
            build_wiki.main(["site", str(cls.web), *wiki, "--release", "none"])
            build_wiki.main(["game", str(Path(temp.name, "game")), *wiki, "--into", str(cls.data)])

    def test_no_page_of_either_wiki_shows_a_raw_mark_token(self):
        for pages_of in (self.web / "site", self.data):
            files = [path for path in pages_of.rglob("*") if path.is_file()]
            self.assertGreater(len(files), 50)
            raw = [path.name for path in files if any(t in path.read_bytes() for t in (b"{pd2rX}", b"{{pd2r"))]
            self.assertEqual(raw, [])

    def test_no_mark_or_tag_is_inside_an_id_or_a_link(self):
        found, wrong = 0, []
        for path in sorted((self.web / "site").glob("*.html")):
            for name, value in re.findall(r'\s(id|href)="([^"]*)', path.read_text(encoding="utf-8")):
                found += 1
                if re.search(r"<|\{\{|\[(?:New|Changed) in pd2rX", value):
                    wrong.append(f"{path.name}: {name}={value}")
        self.assertGreater(found, 1000)
        self.assertEqual(wrong, [])


if __name__ == "__main__":
    unittest.main()
