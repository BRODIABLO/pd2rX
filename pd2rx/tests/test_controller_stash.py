"""Tests for the controller Compendium stash layout (BRODIABLO/Diablo#1195).

The mouse and controller banks hold the same widgets and item data. Only the controller panel's place and scale, its tab
routing, the parked search anchor, the Maps tab's button hints and the collection cards' widget type differ. The panel stays inside the stash half of D2R's controller screen, clear of
the inventory.
Run: python -m unittest discover pd2rx/tests
"""
import copy
import json
import unittest
from pathlib import Path

LAYOUTS = Path(__file__).resolve().parents[2] / "files/data/global/ui/layouts"
# From the middle of the screen, where both controller panels anchor, in HD layout units (2160 to the screen height). D2R's
# controller stone runs from 480 to 3360 of 3840 on a 16:9 screen, and the inventory has the right half of it.
STASH_HALF = (-1440, 0)
ANCHOR = "StashSearchAnchor"  # controller only: off screen, it makes Stash Page Grid hide itself (docs/controller.md)
PARKED = {ANCHOR, "CurrentSharedStashText"}
TAB_ROUTING = ("tabMessages", "onSwitchTabMessage")
PAD_ONLY = {ANCHOR, "pd2rMapsLegend", "pd2rMapsPageLegend"}  # the legends: BRODIABLO/Diablo#1710
# The D-pad skips a FocusableWidget, so the controller's six cards are ButtonWidgets with this art (BRODIABLO/Diablo#1614).
CARDS = {f"CollectionHit{slot}" for slot in range(6)}
CARD_BUTTON = {"filename": "PANEL\\pd2rx\\collection\\unified\\filter-hit",
               "normalFrame": 0, "hoveredFrame": 0, "pressedFrame": 0, "disabledFrame": 0}


def bank(name):
    return json.loads((LAYOUTS / name).read_text("utf-8"))


def without_place(layout):
    """The layout without its base, its panel rect, its tab routing and the controller's own widgets"""
    out = copy.deepcopy(layout)
    del out["basedOn"]
    out["fields"].pop("rect", None)
    out["children"] = [child for child in out["children"] if child["name"] not in PAD_ONLY]
    tabs = next(child for child in out["children"] if child["name"] == "BankTabs")
    for field in TAB_ROUTING:
        tabs["fields"].pop(field, None)
    return out


def as_buttons(layout):
    """The layout with its collection cards as the controller's ButtonWidgets"""
    out = copy.deepcopy(layout)
    body = next(child for child in out["children"] if child["name"] == "CollectionBody")
    for child in body["children"]:
        if child["name"] in CARDS:
            child["type"] = "ButtonWidget"
            child["fields"].update(CARD_BUTTON)
    return out


def spans(node, x=0):
    """(name, left, right) of each widget under node, in the panel's own units"""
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
        self.assertEqual(as_buttons(without_place(self.mouse)), without_place(self.pad))

    def test_the_controller_panel_stays_in_the_stash_half(self):
        place = self.pad["fields"]["rect"]
        placed = list(spans(self.pad))
        self.assertIn("CollectionBody", [name for name, _, _ in placed])
        for name, left, right in placed:
            if name in PARKED:
                continue
            with self.subTest(widget=name):
                self.assertGreaterEqual(place["x"] + left * place["scale"], STASH_HALF[0])
                self.assertLessEqual(place["x"] + right * place["scale"], STASH_HALF[1])

    def test_only_the_controller_bank_hides_the_page_grid(self):
        anchors = {name: x for name, x, _ in spans(self.pad) if name == ANCHOR}
        self.assertGreater(anchors[ANCHOR] * self.pad["fields"]["rect"]["scale"], 3840)
        self.assertNotIn(ANCHOR, [child["name"] for child in self.mouse["children"]])


if __name__ == "__main__":
    unittest.main()
