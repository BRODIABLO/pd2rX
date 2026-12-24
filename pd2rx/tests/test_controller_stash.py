"""Tests for the controller Compendium stash layout (BRODIABLO/Diablo#1195).

The mouse and controller banks hold the same widgets and item data. Only the controller panel's place on screen and the
tab routing differ, and that place keeps every widget in the left half, clear of the inventory.
Run: python -m unittest discover pd2rx/tests
"""
import copy
import json
import unittest
from pathlib import Path

LAYOUTS = Path(__file__).resolve().parents[2] / "files/data/global/ui/layouts"
HALF = 1920  # HD layouts are 2160 units high, so half of a 16:9 screen is 1920. Both controller panels anchor on the middle.
PARKED = {"CurrentSharedStashText"}  # off screen on purpose, in both banks
TAB_ROUTING = ("tabMessages", "onSwitchTabMessage")


def bank(name):
    return json.loads((LAYOUTS / name).read_text("utf-8"))


def without_place(layout):
    """The layout without its base, its panel rect and its tab routing"""
    out = copy.deepcopy(layout)
    del out["basedOn"]
    out["fields"].pop("rect", None)
    tabs = next(child for child in out["children"] if child["name"] == "BankTabs")
    for field in TAB_ROUTING:
        tabs["fields"].pop(field, None)
    return out


def spans(node, x):
    """(name, left, right) of each widget under node, in screen units"""
    for child in node.get("children", []):
        fields = child.get("fields", {})
        rect = fields.get("rect", {})
        left = x + rect.get("x", 0)
        width = rect.get("width", 0) * rect.get("scale", 1)
        if child["type"] == "TabBarWidget":
            width = fields["tabCount"] * fields["tabSize"]["x"]
        if rect:
            yield child["name"], left, left + width
        yield from spans(child, left)


class ControllerStash(unittest.TestCase):
    def setUp(self):
        self.mouse = bank("bankexpansionlayouthd.json")
        self.pad = bank("controller/bankexpansionlayouthd.json")

    def test_both_banks_hold_the_same_widgets_and_items(self):
        self.assertEqual(self.pad["basedOn"], "Controller/BankOriginalLayoutHD.json")
        self.assertEqual(without_place(self.mouse), without_place(self.pad))

    def test_the_controller_panel_stays_in_the_left_half(self):
        placed = list(spans(self.pad, HALF + self.pad["fields"]["rect"]["x"]))
        self.assertIn("CollectionBody", [name for name, _, _ in placed])
        for name, left, right in placed:
            if name in PARKED:
                continue
            with self.subTest(widget=name):
                self.assertGreaterEqual(left, 0)
                self.assertLessEqual(right, HALF)


if __name__ == "__main__":
    unittest.main()
