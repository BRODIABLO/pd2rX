"""plugin/common/loader_settings.h adds what a fresh install sets, to a player's kept file (BRODIABLO/Diablo#1470)."""
import json
import re
import tomllib
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
# How many ground labels the player likes to see is their choice, not something pd2rX depends on.
PREFERENCES = {("d2rcore.items", "floor_item_display_limit")}
# Core UI writes the least that works, not the shipped value (#1808): 19 tabs reach Maps and Bossing, a new install has 995.
MINIMUMS = {("d2rcore.stash", "add_shared_tabs")}


def shipped() -> dict:
    """(section, key) -> value of the mod's d2rloader.toml on a new install."""
    manifest = json.loads((ROOT / "companions/manifest.json").read_text("utf-8"))
    values = {(section, key): value for companion in manifest["companions"]
              for section, keys in companion.get("loader_settings", {}).items() for key, value in keys.items()}
    release = tomllib.loads((ROOT / "release.toml").read_text("utf-8"))

    def required(node):
        if isinstance(node, dict):
            if "required_settings" in node:
                yield from node["required_settings"]
            for child in node.values():
                yield from required(child)

    for setting in required(release):
        values[tuple(setting["key"].rsplit(".", 1))] = setting["value"]
    return values


def restored() -> dict:
    header = (ROOT / "plugin/common/loader_settings.h").read_text("utf-8")
    table = header.split("Settings[] = {", 1)[1].split("\n};", 1)[0]
    rows = re.findall(r'\{"([\w.]+)", "(\w+)", "((?:[^"\\]|\\.)*)",', table)
    return {(section, key): tomllib.loads("v = " + value.replace('\\"', '"'))["v"] for section, key, value in rows}


class LoaderSettings(unittest.TestCase):
    def test_every_shipped_setting_is_restored_or_named_as_a_preference(self):
        self.assertEqual(set(restored()), set(shipped()) - PREFERENCES)

    def test_restored_values_are_the_shipped_ones(self):
        new = shipped()
        for name, value in restored().items():
            if name not in MINIMUMS:
                self.assertEqual(value, new[name], name)


if __name__ == "__main__":
    unittest.main()
