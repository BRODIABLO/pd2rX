"""D2R's GameplayOptionsPanel hides, on open, every table row that holds no widget named after one of its own settings.
A plugin row (settings-host/rows.h) shows only with such a name inside: an empty Widget under its label
(BRODIABLO/Diablo#1535, PD2R #2238)."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OPTIONS = ROOT / "files/data/global/ui/layouts/gameplayoptionspanelhd.json"
ROWS = ROOT / "plugin/settings-host/rows.h"
# layouts hold // and /* */ comments and trailing commas: drop them outside strings, then json.loads
TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', re.S)


def load(path: Path) -> dict:
    text = TOKEN.sub(lambda m: m.group(0) if m.group(0).startswith('"') else "", path.read_text("utf-8-sig"))
    return json.loads(re.sub(r",(\s*[}\]])", r"\1", text))


def walk(widget: dict):
    yield widget
    for child in widget.get("children", []):
        yield from walk(child)


def is_plugin(name: str) -> bool:
    """A plugin's row, label or toggle is "<plugin>/<key>...", its dropdown "<plugin>:<key>"."""
    return "/" in name or ":" in name


def unanchored(panel: dict) -> list[str]:
    """The plugin rows D2R would hide: no widget inside named after a setting that an earlier D2R row holds."""
    settings, bad = set(), []
    for row in (w for w in walk(panel) if w.get("type") == "TableRowWidget"):
        inside = {w["name"] for w in walk(row) if "name" in w}
        if not is_plugin(row["name"]):
            settings |= {w["name"] for w in walk(row) if "onUpdateMessage" in w.get("fields", {})
                         or w.get("type") == "ToggleButtonWidget"}
        elif not inside & settings:
            bad.append(row["name"])
    return bad


class SettingsHostRows(unittest.TestCase):
    def test_a_row_without_an_anchor_is_caught(self):
        def panel(*label_children):
            return {"children": [
                {"type": "TableRowWidget", "name": "Row AutoGold",
                 "children": [{"type": "ToggleButtonWidget", "name": "AutoGold"}]},
                {"type": "TableRowWidget", "name": "Row a/b",
                 "children": [{"type": "TextBoxWidget", "name": "a/b:text", "children": list(label_children)}]}]}
        self.assertEqual(unanchored(panel()), ["Row a/b"])
        self.assertEqual(unanchored(panel({"type": "Widget", "name": "NoSuchSetting"})), ["Row a/b"])
        self.assertEqual(unanchored(panel({"type": "Widget", "name": "AutoGold"})), [])

    def test_d2r_keeps_every_plugin_row(self):
        self.assertEqual(unanchored(load(OPTIONS)), [])

    def test_every_options_dropdown_of_the_host_has_its_layout_row(self):
        table = re.findall(r'^\t\{"([^"]+)", "([^"]+)", (\w+)', ROWS.read_text("utf-8"), re.M)
        widgets = {w.get("name"): w for w in walk(load(OPTIONS))}
        options = [entry for entry in table if not entry[0].startswith("loot-filter/")]
        self.assertTrue(options)
        for row, widget, labels in options:
            text = re.search(rf"{labels}\[\] = \{{(.*?)\}};", ROWS.read_text("utf-8"), re.S).group(1)
            self.assertIn(f"Row {row}", widgets)
            self.assertEqual(widgets[widget]["type"], "DropdownListWidget")
            self.assertEqual(widgets[widget]["fields"]["states"], re.findall(r'"([^"]*)"', text))


if __name__ == "__main__":
    unittest.main()
