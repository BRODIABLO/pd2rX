"""Skill Previews (BRODIABLO/Diablo#1806): the committed pages match the tables and clips, list every tree skill in tree
order, are reached from the skill tree, and the generator's --check fails on a stale page or a broken clip."""
import csv
import io
import json
import shutil
import struct
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "skill_previews"))
import generate as gen  # noqa: E402

CLASSES = ("amazon", "sorceress", "necromancer", "paladin", "barbarian", "druid", "assassin", "warlock")


def layout(path: Path) -> dict:
    return json.loads("\n".join(x for x in path.read_text("utf-8").split("\n") if not x.startswith("//")))


def walk(node):
    yield node
    for child in node.get("children", []):
        yield from walk(child)


def run_check(root: Path) -> tuple[int, str]:
    out = io.StringIO()
    with redirect_stdout(out):
        code = gen.main(["--check", "--root", str(root)])
    return code, out.getvalue()


def sprite(frame_w: int, height: int, frames: int, version: int = 61) -> bytes:
    size = frame_w * frames * height * gen.PIXEL_BYTES[version]
    head = gen.HEADER.pack(b"SpA1", version, frame_w, frame_w * frames, height, 0, frames, 0, 0, size, 4)
    return head + bytes(size)


class Committed(unittest.TestCase):
    def test_check_passes(self):
        self.assertEqual(run_check(ROOT), (0, "skill previews are up to date\n"))

    def test_every_tree_skill_is_on_its_class_page_in_tree_order(self):
        def table(name):
            with open(ROOT / gen.EXCEL / name, encoding="utf-8-sig", newline="") as f:
                return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))

        desc = {r["skilldesc"]: r for r in table("skilldesc.txt")}
        codes = dict(zip(("ama", "sor", "nec", "pal", "bar", "dru", "ass", "war"), CLASSES))
        want: dict[str, list] = {name: [] for name in CLASSES}
        for skill in table("skills.txt"):
            d = desc.get(skill["skilldesc"])
            if skill["charclass"] in codes and d and d["SkillPage"] not in ("", "0"):
                # tabs left to right are SkillPage 3, 2, 1
                order = (-int(d["SkillPage"]), int(d["SkillRow"]), int(d["SkillColumn"]))
                want[codes[skill["charclass"]]].append((order, "@" + d["str name"]))
        for name, rows in want.items():
            with self.subTest(page=name):
                page = layout(ROOT / gen.LAYOUTS / f"{name}hd.json")
                have = [w["fields"]["text"] for w in walk(page) if w["name"].startswith("Name")]
                self.assertEqual(have, [key for _, key in sorted(rows)])

    def test_rows_do_not_overlap_and_the_scroll_content_reaches_the_last(self):
        for name in CLASSES:
            with self.subTest(page=name):
                content = next(w for w in walk(layout(ROOT / gen.LAYOUTS / f"{name}hd.json")) if w["name"] == "Content")
                y = 0
                for row in content["children"]:
                    self.assertEqual(row["fields"]["rect"]["y"], y)
                    y += row["fields"]["rect"]["height"]
                self.assertEqual(content["fields"]["rect"]["height"], y)

    def test_skill_tree_button_opens_the_choice_and_each_button_opens_its_page(self):
        tree = (ROOT / "files/data/global/ui/layouts/skillstreepanelhd.json").read_text("utf-8")
        self.assertIn('"onClickMessage": "PanelManager:OpenPanel:skill-previews/classes"', tree)
        buttons = [w for w in walk(layout(ROOT / gen.LAYOUTS / "classeshd.json"))
                   if w["type"] == "ButtonWidget" and w["name"] != "CloseButton"]
        self.assertEqual([b["fields"]["onClickMessage"] for b in buttons],
                         [f"PanelManager:OpenPanel:skill-previews/{name}" for name in CLASSES])
        for name in ("classes", *CLASSES):
            with self.subTest(page=name):
                page = layout(ROOT / gen.LAYOUTS / f"{name}hd.json")
                self.assertEqual(page["name"], f"skill-previews/{name}")
                close = next(w for w in walk(page) if w["name"] == "CloseButton")["fields"]
                self.assertEqual(close["onClickMessage"], f"PanelManager:ClosePanel:skill-previews/{name}")
                self.assertIs(close["acceptsEscKeyEverywhere"], True)


class CheckFails(unittest.TestCase):
    """--check on a copy of the files it reads, broken one way at a time."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        for rel in (f"{gen.EXCEL}/skills.txt", f"{gen.EXCEL}/skilldesc.txt", gen.STRINGS):
            (self.root / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / rel, self.root / rel)
        self.clips = self.root / gen.UI / gen.CLIPS
        self.clips.mkdir(parents=True)
        # Fire Ball, as a tiny clip and its half-size twin
        (self.clips / "47.sprite").write_bytes(sprite(400, 224, 2))
        (self.clips / "47.lowend.sprite").write_bytes(sprite(200, 112, 2))
        with redirect_stdout(io.StringIO()):
            gen.main(["--root", str(self.root)])
        self.assertEqual(run_check(self.root)[0], 0)

    def fails(self, *words: str):
        code, out = run_check(self.root)
        self.assertEqual(code, 1, out)
        for word in words:
            self.assertIn(word, out)

    def test_out_of_date_page(self):
        page = self.root / gen.LAYOUTS / "sorceresshd.json"
        page.write_text(page.read_text("utf-8").replace('"fps": 12', '"fps": 10'), "utf-8")
        self.fails("sorceresshd.json is out of date")

    def test_new_clip_makes_its_page_out_of_date(self):
        (self.clips / "64.sprite").write_bytes(sprite(400, 224, 2))
        (self.clips / "64.lowend.sprite").write_bytes(sprite(200, 112, 2))
        self.fails("sorceresshd.json is out of date")

    def test_missing_sprite(self):
        (self.clips / "47.lowend.sprite").unlink()
        self.fails("names a missing sprite", "47.lowend.sprite")

    def test_size_that_does_not_match_the_header(self):
        good = sprite(400, 224, 2)
        for name, data in (("short", good[:-16]), ("strip", good[:20] + struct.pack("<I", 3) + good[24:])):
            with self.subTest(name):
                (self.clips / "47.sprite").write_bytes(data)
                self.fails("47.sprite: ")

    def test_clip_of_no_tree_skill(self):
        (self.clips / "0.sprite").write_bytes(sprite(400, 224, 2))
        (self.clips / "0.lowend.sprite").write_bytes(sprite(200, 112, 2))
        self.fails("not the *Id of a tree skill")

    def test_clip_that_is_not_400x224(self):
        (self.clips / "47.sprite").write_bytes(sprite(400, 200, 2))
        self.fails("47.sprite: a frame is 400x200, not 400x224")

    def test_twin_of_another_size_or_length(self):
        for name, twin in (("full size", sprite(400, 224, 2)), ("short", sprite(200, 112, 1))):
            with self.subTest(name):
                (self.clips / "47.lowend.sprite").write_bytes(twin)
                self.fails("47.sprite: 47.lowend.sprite is", "not 2 of 200x112")


if __name__ == "__main__":
    unittest.main()
