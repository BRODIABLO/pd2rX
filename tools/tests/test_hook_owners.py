"""One owner per hook site (#945).

Two plugins cannot own one entry (d2rAI-toolkit knowledge/engine-re.md): core-rules owns the cube executor; the Almanac
writes use slot 14 of the item spell handler table (no hook, no listener).

Native maps (#2353, B0 #2359): the section-3 hook-owner table of docs/research/pd2-native-maps/phase0-runtime.md is
OWNERS below. Cartographer is retired (#2367): the native parts always install, and nothing keys on cartographer.dll.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PLUGIN = ROOT / "plugin"

# site -> the one PD2 file that may hook it. A native part never adds a second hook on a taken site: it extends that
# owner's handler.
OWNERS = {
    "ItemSpellCheck": "core-events/maps/native_open.cpp",  # B1
    "ItemSpellUse": "core-events/maps/native_open.cpp",  # B1
    "SpawnCore": "core-events/map_open.cpp",  # B2 extends OnSpawnCore with the monster map stats
    "PresetSpawn": "core-events/map_open.cpp",  # B3 extends OnPresetSpawn
    "AreaMonsterLevel": "core-events/maps/native_area.cpp",  # B3, the toolkit's AreaMonsterLevelFn signature
    "DropItemAt": "core-events/maps/native_area.cpp",  # B3: the map drop flags on the drop request, not ItemSpawn
    "RoomPopulate": "core-events/map_events.cpp",
    "AutoMapTileLookup": "core-ui/level_automap.cpp",  # #2346: level 170's wall rows
}
# Hooked today: each must stay hooked by exactly that file, so a renamed constant fails instead of passing
TODAY = ("SpawnCore", "PresetSpawn", "RoomPopulate", "AreaMonsterLevel", "DropItemAt")
# Never hooked by a PD2 plugin: D2RCore's (ItemSpawn); MonsterSpawned and its MonsterSetup stay off (the spawn core
# serves the map stats); the PluginSDK's host frame callback serves PlayerTick's rule (BRODIABLO/Diablo#1576);
# RoomActivate was hooked only beside Cartographer (#2367); a map use is a client command 0x26 wrapper
# (BRODIABLO/Diablo#1592)
NEVER = ("ItemSpawn", "PlayerRegenEvent", "PlayerTick", "MonsterSpawned", "MonsterSetup", "RoomActivate", "UseItem")
# Called only, never hooked
CALLS_ONLY = ("OpenRedPortal", "GameCounter")


def sources():
    return {p: p.read_text(encoding="utf-8") for d in ("core-rules", "core-events", "core-ui") for p in (PLUGIN / d).rglob("*.cpp")}


def pattern(text, expr):
    """A HookBySignature pattern argument as its bytes: a literal, or a constant of literals defined in that file."""
    if not expr.startswith('"'):
        m = re.search(r"\b" + re.escape(expr) + r"\b[^=;(]*=\s*((?:\"[^\"]*\"\s*)+);", text)
        if not m:  # shortcut: d2r::sig::X.pattern and other shared names key by their spelling, resolve them if one is shared
            return expr
        expr = m.group(1)
    return " ".join("".join(re.findall(r'"([^"]*)"', expr)).lower().split())


def installs():
    """{site: [files]} of every hook in the PD2 plugins: `InstallInlineHook(<constant>,` keys by the constant;
    `sigscan::HookBySignature(context, "<label>", <pattern>, <offset>,` keys by the label and by pattern@offset."""
    found = {}
    for path, text in sources().items():
        rel = path.relative_to(PLUGIN).as_posix()
        for name in re.findall(r"InstallInlineHook\(\s*(?:\w+::)*(\w+)(?:\.rva)?\s*,", text):
            found.setdefault(name, []).append(rel)
        for label, expr, offset in re.findall(r'HookBySignature\(\s*\w+\s*,\s*"([^"]+)"\s*,\s*((?:"[^"]*"\s*)+|[\w:.]+)\s*,\s*([^,]+?)\s*,', text):
            found.setdefault(label, []).append(rel)
            found.setdefault(f"sig:{pattern(text, expr.strip())}@{offset}", []).append(rel)
    return found


class HookOwners(unittest.TestCase):
    def test_every_hook_site_has_one_owner(self):
        for name, files in installs().items():
            self.assertEqual(len(files), 1, f"{name} is hooked in {files}")

    def test_section_3_sites_have_their_owner(self):
        hooks = installs()
        for site, owner in OWNERS.items():
            for path in hooks.get(site, []):
                self.assertEqual(path, owner, f"{site} is hooked in {path}; its owner is {owner}")
        for site in TODAY:
            self.assertEqual(hooks.get(site), [OWNERS[site]], site)
        for site in NEVER + CALLS_ONLY:
            self.assertNotIn(site, hooks, f"{site} must not be hooked")

    def test_spell_table_slot_0_is_the_uber_keys(self):
        # Slot 0 (spell 19) is uber_entry.cpp's table patch (no hook); B1 must not write either table
        for path, text in sources().items():
            rel = path.relative_to(PLUGIN).as_posix()
            bare = re.findall(r"PatchWriteU64\(\s*d2r::sig::(ItemSpellCheckTable|ItemSpellUseTable)\.rva\s*,", text)
            if rel == "core-events/uber_entry.cpp":
                self.assertEqual(sorted(bare), ["ItemSpellCheckTable", "ItemSpellUseTable"], rel)
            else:
                self.assertEqual(bare, [], f"{rel} writes item spell table slot 0")
            if path.name.startswith("native_"):
                self.assertNotRegex(text, r"PatchWriteU64\(\s*d2r::sig::ItemSpell(Check|Use)Table", rel)

    def test_cube_executor_is_core_rules(self):
        self.assertEqual(installs()["CubeExecutor"], ["core-rules/cube_rules.cpp"])

    def test_cube_rows_are_switched_on_from_the_sdk(self):
        # A table edit listener switches the op-31 and op-32 rows on; nothing writes a loaded row (BRODIABLO/Diablo#1594)
        text = (PLUGIN / "core-rules" / "cube_rules.cpp").read_text(encoding="utf-8")
        self.assertIn("g_tables->registerTableEditListener(context, &editor, &editing)", text)
        for path, source in sources().items():
            self.assertNotRegex(source, r"\[(?:d2r::rva::)?CubeEnabled\]\s*=[^=]", path.name)

    def test_mercenary_and_shadow_warrior_thinks_are_not_hooks(self):
        # Both go through the SDK's AI wrapper (core-rules/sdk_functions/monster_ai.cpp, BRODIABLO/Diablo#1595)
        for name, row in (("merc_ai.cpp", "HireableRow, &MercThink"), ("summon_ai.cpp", "ShadowWarriorRow, &ShadowWarriorThink")):
            text = (PLUGIN / "core-rules" / name).read_text(encoding="utf-8")
            self.assertIn(f"monster_ai::SwapThink(context, {row}, ", text, name)
        for site in ("MercThink", "SwThinkEntry", "swThink"):
            self.assertNotIn(site, installs(), site)

    def test_item_event_functions_are_not_hooks(self):
        # All of them go through the SDK's item effect listener (core-rules/sdk_functions/item_effects.cpp,
        # BRODIABLO/Diablo#1591)
        owners = {}
        for path in sorted((PLUGIN / "core-rules").rglob("*.cpp")):
            for handler in re.findall(r"item_effects::Add\(context, ([^,]+),", path.read_text(encoding="utf-8")):
                owners.setdefault(handler, []).append(path.name)
        self.assertEqual(owners, {"1": ["chilling_armor.cpp"], "6": ["thorns.cpp"], "15": ["crushing_blow.cpp"],
                                  "16": ["crushing_blow.cpp"], "20": ["spin_splash.cpp"], "23": ["blood_golem.cpp"], "27": ["clay_golem_slow.cpp"],
                                  "d2r::rva::AuraEventUnused": ["revive_events.cpp"]})
        self.assertNotIn("ThornsUnitEvent", installs())

    def test_cube_search_has_no_desecration_trigger(self):
        self.assertEqual(installs()["CubeRecipeSearch"], ["core-events/cube_ops.cpp"])
        self.assertNotIn("Desecrate", (PLUGIN / "core-events" / "cube_ops.cpp").read_text(encoding="utf-8"))

    def test_nothing_looks_for_cartographer(self):
        # Only native_open.cpp (B1) hooks the dispatchers; Cartographer is retired (#2367): no switch, no service, no header
        spells = installs()
        for name in ("ItemSpellUse", "ItemSpellCheck"):
            self.assertEqual(spells.get(name), ["core-events/maps/native_open.cpp"], name)
        for path, text in sources().items():
            for old in ("cartographer.dll", "NativeMapsOff", "CartographerLoaded", "cartographer_", "carto::"):
                self.assertNotIn(old, text, path.name)
        self.assertEqual(list((PLUGIN / "common").glob("cartographer_*")), [])

    def test_almanac_is_a_client_command_wrapper_not_a_hook_or_a_listener(self):
        # A right-click raises no ItemInteraction event (Slot4, #975) and the map open owns both dispatchers, so the
        # Almanac wraps client command 0x26, use an item (BRODIABLO/Diablo#1575)
        self.assertFalse((PLUGIN / "core-events" / "almanac.cpp").exists())
        text = (PLUGIN / "core-rules" / "almanac.cpp").read_text(encoding="utf-8")
        self.assertIn("network->wrapClientCommand(context, &wrap, &handle)", text)
        self.assertNotIn("PatchWriteU64", text)
        self.assertNotIn("InstallInlineHook", text)
        self.assertNotIn("registerListener", text)
        self.assertNotIn("almanac-diag", text)
        self.assertNotIn("UnlimitedIdentifySpell", (PLUGIN / "core-events" / "map_open.cpp").read_text(encoding="utf-8"))

    def test_map_use_map_gheed_prices_and_shared_shrines_run_from_the_sdk(self):
        # BRODIABLO/Diablo#1592: a command wrapper, a vendor price listener and an object operate listener
        events = (PLUGIN / "core-events" / "map_events.cpp").read_text(encoding="utf-8")
        self.assertRegex(events, r"\.opcode = D2RL::ClientCommands::UseItemOpcode, \.callback = OnUseItem\b")
        gheed = (PLUGIN / "core-events" / "maps" / "gheed_store.cpp").read_text(encoding="utf-8")
        self.assertIn("interactions->registerVendorPriceListener(context, &listener, &handle)", gheed)
        price = gheed[gheed.index("auto IsStock("):]
        # The store window's price comes without the vendor, so a rule that needs him shows another price than is charged
        self.assertNotIn("event->vendor", price)
        shrines = (PLUGIN / "core-rules" / "shrine_rules.cpp").read_text(encoding="utf-8")
        self.assertIn("registerObjectOperateListener(", shrines)

    def test_quest_and_seal_drops_run_from_the_sdk(self):
        # BRODIABLO/Diablo#1593: a treasure roll listener and a monster drop listener
        quest = (PLUGIN / "core-rules" / "skill" / "quest_drop_game.cpp").read_text(encoding="utf-8")
        self.assertIn("world->registerTreasureRollListener(context, &listener, &handle)", quest)
        self.assertNotRegex(quest, r"RedirectCall\(|VirtualAlloc\(|InstallInlineHook\(|TreasureRollAction::Skip")
        loot = (PLUGIN / "core-rules" / "loot_rules.cpp").read_text(encoding="utf-8")
        self.assertIn("lifecycle->registerMonsterDropListener(context, &listener, &handle)", loot)
        self.assertNotRegex(loot, r"ModeCmdInit|SealSweepKillReturn")

    def test_almanac_use_slot_matches_entry_18_and_stays_in_inventory_only(self):
        engine = (PLUGIN / "common" / "pd2_engine.h").read_text(encoding="utf-8")
        self.assertIn("AlmanacUseSlot = 14", engine)
        rules = (PLUGIN / "core-rules" / "item" / "books.cpp").read_text(encoding="utf-8")
        self.assertIn("{UnlimitedPortalCheck, UnlimitedPortalUse, 1, 0, AlmanacUseSlot, 1}", rules)
        text = (PLUGIN / "core-rules" / "almanac.cpp").read_text(encoding="utf-8")
        self.assertRegex(text, r"(?s)if \(item\.container != items::ItemContainer::Inventory \|\| item\.owner != player\) \{"
                               r"(?:(?!\n\t\}).)*?return net::ClientCommandOutcome::Done;\n\t\}\n\tIdentifyAll\(")


if __name__ == "__main__":
    unittest.main()
