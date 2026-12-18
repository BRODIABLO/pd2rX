"""Validate the #911 probability proof and its source-table witnesses."""

import re
import sys
import unittest
from fractions import Fraction as F
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import soul_drops as lab  # noqa: E402


class SoulShardOdds(unittest.TestCase):
    def test_native_admission_and_stat_cap(self):
        offline = [lab.exponent(p) for p in lab.PLAYERS]
        self.assertEqual(offline, [1, 2, 3, 4])
        self.assertEqual([lab.scaled_nodrop(16, 16, n) for n in offline], [16, 5, 2, 1])
        self.assertEqual(lab.exponent(8, party=8), 8)
        self.assertEqual(lab.exponent(8, party=8, stat100=2), 2)
        self.assertEqual(lab.scaled_nodrop(16, 16, 8), 0)
        self.assertEqual(lab.scaled_nodrop(0, 16, 8), 0)

    def test_all_approved_categories_hit_p1_and_scale_under_same_graph(self):
        self.assertEqual(len(lab.TARGETS), 34)
        for source, target in lab.TARGETS.items():
            classes = lab.lab_graph(target)
            for players, multiplier in zip(lab.PLAYERS, (F(1), F(32, 21), F(16, 9), F(32, 17))):
                with self.subTest(source=source, players=players):
                    items = lab.distribution(classes, lab.GATE, lab.exponent(players))
                    success = target * multiplier
                    self.assertEqual(items, {lab.Drop(): 1 - success, lab.Drop(shards=1): success})
                    self.assertLessEqual(max(sum(w for _, w in tc.entries) for tc in classes.values()), 1000)

    def test_ordinary_worked_examples(self):
        hell = lab.lab_graph(F(1, 500000))
        t3 = lab.lab_graph(F(1, 160000))
        self.assertEqual(hell["Soul lab payload 1"].entries, (("Soul lab payload 2", 1), (lab.MISS, 249)))
        self.assertEqual(t3["Soul lab payload 1"].entries, (("Soul lab payload 2", 1), (lab.MISS, 79)))
        self.assertEqual(hell["Soul lab payload 2"].entries, ((lab.SHARD, 1), (lab.MISS, 999)))
        self.assertEqual(t3["Soul lab payload 2"], hell["Soul lab payload 2"])

    def test_a_shared_cap_clips_a_suffix_and_displaces_loot_if_reserved_first(self):
        lab_classes = lab.lab_graph(F(1, 20))
        rows = {**lab_classes, "loot": lab.TC(-6, 0, (("r01", 6),))}
        rows["suffix"] = lab.TC(-2, 0, (("loot", 1), (lab.GATE, 1)))
        rows["prefix"] = lab.TC(-2, 0, ((lab.GATE, 1), ("loot", 1)))
        self.assertEqual(lab.distribution(rows, "suffix", 1), {lab.Drop(old_items=6): F(1)})
        self.assertEqual(lab.distribution(rows, "prefix", 1),
                         {lab.Drop(old_items=5, shards=1): F(1, 20), lab.Drop(old_items=6): F(19, 20)})
        self.assertEqual(lab.distribution(rows, "loot", 1), {lab.Drop(old_items=6): F(1)})
        self.assertEqual(lab.shard_probability(lab.distribution(rows, lab.GATE, 1, cap=1)), F(1, 20))

    def test_source_table_witnesses_for_existing_loot(self):
        rows = lab.load_tcs(lab.ROOT)
        hell = rows["Act 1 (H) H2H A"]
        t3 = rows["Map H2H t3"]
        self.assertEqual((hell.picks, hell.no_drop, sum(w for _, w in hell.entries)), (1, 95, 903))
        self.assertEqual((t3.picks, t3.no_drop, sum(w for _, w in t3.entries)), (1, 95, 903))
        self.assertEqual(rows["Map Miniboss t3"].entries, ())
        for root, count in (("Duriel (H)", 6), ("Map Boss T3", 5), ("UberAncients", 6), ("Uber Izual", 6)):
            with self.subTest(root=root):
                self.assertEqual(lab.distribution(rows, root, 1), {lab.Drop(old_items=count): F(1)})

    def test_act_boss_map_copies_share_base_and_quest_classes(self):
        monstats = {row["Id"]: row for row in lab.read_rows(lab.ROOT, "monstats")}
        for boss in ("andariel", "duriel", "mephisto", "diablo", "baalcrab"):
            for field in ("TreasureClass(H)", "TreasureClassQuest(H)"):
                with self.subTest(boss=boss, field=field):
                    self.assertEqual(monstats[boss][field], monstats[boss + "Map"][field])


class CommittedHellGates(unittest.TestCase):
    """BRODIABLO/Diablo#914 and #915: the rows in files/data and the plugin header that names them."""

    HEADER = lab.ROOT / "plugin" / "common" / "soul_shard_drop.h"

    @classmethod
    def setUpClass(cls):
        cls.rows = lab.load_tcs(lab.ROOT)

    def test_the_table_holds_the_generated_rows(self):
        path = lab.ROOT / lab.EXCEL / "treasureclassex.txt"
        lines = path.read_bytes().decode("utf-8").split("\r\n")
        header = lines[0].split("\t")
        for line in lab.committed_lines(header):
            self.assertIn(line, lines)

    def test_every_gate_hits_its_p1_target_and_scales_like_native_nodrop(self):
        for key, source in lab.COMMITTED_GATES.items():
            target = lab.TARGETS[source]
            gate = f"Soul Gate {key}"
            self.assertEqual((self.rows[gate].picks, self.rows[gate].no_drop), (1, 16))
            for players, multiplier in zip(lab.PLAYERS, (F(1), F(32, 21), F(16, 9), F(32, 17))):
                with self.subTest(gate=gate, players=players):
                    items = lab.distribution(self.rows, gate, lab.exponent(players), cap=1)
                    success = target * multiplier
                    # one call, at most one result: no existing item can appear, whatever the player count
                    self.assertEqual(items, {lab.Drop(): 1 - success, lab.Drop(shards=1): success})
            for tc in (self.rows[gate], *(self.rows[n] for n in self.rows if n.startswith(f"Soul Pay {key} "))):
                self.assertLessEqual(sum(w for _, w in tc.entries), 1000)

    def test_nearby_party_and_stat_cap_follow_the_same_gate(self):
        for key, source in lab.COMMITTED_GATES.items():
            target = lab.TARGETS[source]
            for players, multiplier in zip(lab.PLAYERS, (F(1), F(16, 9), F(2), F(2))):
                items = lab.distribution(self.rows, f"Soul Gate {key}", lab.exponent(players, players), cap=1)
                self.assertEqual(lab.shard_probability(items), target * multiplier)

    def test_no_existing_class_names_a_soul_row(self):
        soul = {name for name in self.rows if name.startswith("Soul ")}
        self.assertEqual(len(soul), len(lab.committed_rows()))
        for name, tc in self.rows.items():
            if name not in soul:
                self.assertFalse({item for item, _ in tc.entries} & soul, name)

    def test_header_names_every_gate_and_the_act_boss_classes(self):
        text = self.HEADER.read_text(encoding="utf-8")
        used = set(re.findall(r'"Soul Gate ([A-Za-z0-9]+)"', text))
        self.assertEqual(used, set(lab.COMMITTED_GATES))
        monstats = lab.read_rows(lab.ROOT, "monstats")
        for header_name, mon_id in (("Andariel", "andariel"), ("Duriel", "duriel"), ("Mephisto", "mephisto"),
                                    ("Diablo", "diablo"), ("Baal", "baalcrab")):
            index = int(next(row["*hcIdx"] for row in monstats if row["Id"] == mon_id))
            self.assertIn(f"{header_name}Class = {index}", text)

    def test_desecrated_ordinary_is_one_and_a_half_ordinary(self):
        classes = self.rows
        self.assertEqual(lab.shard_probability(lab.distribution(classes, "Soul Gate OrdinaryD", 1, cap=1)), F(3, 200000))
        self.assertEqual(lab.shard_probability(lab.distribution(classes, "Soul Gate Ordinary", 1, cap=1)), F(1, 100000))


class MapGates(unittest.TestCase):
    """BRODIABLO/Diablo#915: the T1-T4 map categories, their completion encounters and the shared classes."""

    HEADER = (lab.ROOT / "plugin" / "common" / "soul_shard_drop.h").read_text(encoding="utf-8")
    AREA = (lab.ROOT / "plugin" / "core-events" / "maps" / "native_area.h").read_text(encoding="utf-8")
    OPEN = (lab.ROOT / "plugin" / "core-events" / "maps" / "native_open.h").read_text(encoding="utf-8")
    DUNGEON = (lab.ROOT / "plugin" / "core-events" / "maps" / "native_dungeon.cpp").read_text(encoding="utf-8")

    @classmethod
    def setUpClass(cls):
        cls.rows = lab.load_tcs(lab.ROOT)
        # monstats rows count without the Expansion divider, as the game does (native_area.h)
        cls.names = [row["Id"] for row in lab.read_rows(lab.ROOT, "monstats") if row["Id"] != "Expansion"]
        block = cls.OPEN[cls.OPEN.index("Tiers[] = {"):]
        block = block[:block.index("};")]
        cls.tiers = [int(n) for line in block.splitlines()[1:] for n in re.findall(r"(?<![\w/])\d(?=,)", line.split("//")[0])]
        cls.encounters = {int(m[1]): [int(m[2]), int(m[3])] for m in re.finditer(
            r"\{(\d+), \{(\d+), (\d+)\}\},\s+//", cls.HEADER[cls.HEADER.index("Encounters[] = {"):])}
        cls.comments = dict(re.findall(r"\{(\d+), \{\d+, \d+\}\},\s+// (\w+)", cls.HEADER))

    def tier(self, level):
        return self.tiers[level - 171]

    def test_every_map_target_is_a_committed_gate_at_its_tier(self):
        gates = {**lab.MAP_GATES, **lab.UNIQUE_MAP_GATES}
        for tier in lab.TIERS:
            self.assertEqual(gates[f"MapT{tier}"], f"Ordinary T{tier}")
            self.assertEqual(gates[f"DoneT{tier}"], f"T{tier} completion")
        self.assertEqual(len(self.tiers), 53)
        self.assertEqual(lab.TARGETS["Ordinary T1"], F(1, 50000))
        self.assertEqual(lab.TARGETS["T4 completion"], F(1, 4))
        # #1295: the unique maps one step above T4 (Vincent, 2026-12-18)
        self.assertEqual(lab.TARGETS["Ordinary T5"], lab.TARGETS["Ordinary T4"] * F(5, 4))
        self.assertEqual(lab.TARGETS["T5 completion"], lab.TARGETS["T4 completion"] + F(1, 20))
        for gate, target in (("MapChampion", F(1, 5000)), ("MapUnique", F(1, 1000)), ("MapSuper", F(1, 200)),
                             ("MapMini", F(1, 40))):
            items = lab.distribution(self.rows, f"Soul Gate {gate}", 1, cap=1)
            self.assertEqual(lab.shard_probability(items), target)

    def test_each_encounter_boss_is_the_named_monster(self):
        self.assertTrue(self.encounters)
        for level, bosses in self.encounters.items():
            self.assertEqual(self.names[bosses[0]], self.comments[str(level)], level)
        self.assertEqual({self.names[b] for b in self.encounters[176]}, {"baalminionboss", "griswoldmap"})

    def test_the_encounters_are_the_tier_one_to_five_final_levels(self):
        tiered = {171 + i for i, tier in enumerate(self.tiers) if 1 <= tier <= 5}
        # the three Tier 4 entrance levels hold a miniboss; their second level holds the final. A unique map (T5) completes
        # on one level: Zhar's wings, the Warlord's and Fallen Gardens' first levels, Ureh's city and Djinn's first two levels
        # hold none, Imperial completes in its arena, and the Outer Void (201) on its third boss step, not a fixed class.
        self.assertEqual(tiered - set(self.encounters),
                         {189, 194, 206, 198, 199, 200, 201, 202, 204, 210, 213, 215, 216})
        self.assertEqual(set(self.encounters) - tiered, set())
        self.assertIn("OuterVoidLevel = 201;", self.HEADER)

    def test_the_encounter_bosses_are_the_swapped_bosses_of_native_area(self):
        swaps = {}
        for m in re.finditer(r"\{(\d+), Placeholder[ABC], (\d+)\},", self.AREA):
            swaps.setdefault(int(m[1]), set()).add(int(m[2]))
        for m in re.finditer(r"\{ImperialBossRoom, Placeholder\w+, (\d+)\},", self.AREA):
            swaps.setdefault(212, set()).add(int(m[1]))
        for level, bosses in self.encounters.items():
            expected = {b for b in bosses if b}
            if level in (208, 209):
                self.assertNotIn(level, swaps, "the preset names the class: no swap")
                self.assertEqual(self.names[next(iter(expected))], {208: "SkovosBoss", 209: "DemonRoadBoss"}[level])
            elif self.tier(level) == 5:
                # a unique map's level swaps in its minibosses and adds too; the final is one of its swaps
                self.assertLessEqual(expected, swaps[level], level)
            else:
                self.assertEqual(swaps[level], expected, level)

    def test_the_unique_map_finals_open_the_gold_portal(self):
        unique = (lab.ROOT / "plugin" / "core-events" / "maps" / "native_unique.h").read_text(encoding="utf-8")
        ids = {name: int(value) for name, value in re.findall(r"inline constexpr int32_t (\w+) = (\d+);", unique)}
        finals = {self.encounters[level][0] for level in self.encounters if self.tier(level) == 5}
        # native_unique.cpp's gold portal bosses, plus Djinn's and Na-Krul's swapped finals
        self.assertEqual({self.names[c] for c in finals},
                         {"ZharTheMad", "WarlordOfBlood", "Iskatu", "ImperialPalaceBoss", "CityofUrehBoss", "DjinnLightBoss",
                          "NaKrulBoss"})
        for name in ("Zhar", "Warlord", "Iskatu", "ImperialBoss", "UrehBoss"):
            self.assertIn(ids[name], finals, name)

    def test_the_unique_map_minibosses_are_the_named_monsters(self):
        block = self.HEADER[self.HEADER.index("UniqueMapMinibosses[] = {"):]
        classes = [int(n) for n in re.findall(r"\d+", block[block.index("{"):block.index("}")])]
        self.assertEqual([self.names[c] for c in classes],
                         ["ZharMiniBossBigHead", "ZharMiniBossBaboon", "ZharMiniBossCantor", "WarlordMiniBossShaman",
                          "WarlordMiniBossDefiler", "ImperialPalaceMiniBoss", "CityofUrehMiniBoss"])

    def test_the_miniboss_classes_are_the_native_dungeon_bosses(self):
        dungeon = {int(m[1]): int(m[2]) for m in re.finditer(r"\{(\d+), (\d+), \d+, \d+\},", self.DUNGEON)}
        header = {int(n) for n in re.findall(r"monClass == (\d+)", self.HEADER)}
        self.assertEqual(header, set(dungeon.values()))
        self.assertEqual({self.names[c] for c in header}, {"willowispboss", "RadamentBoss", "SharpToothBoss"})
        for level in dungeon:
            self.assertEqual(self.tier(level), 4)

    def test_no_map_level_lists_a_campaign_act_boss_and_the_map_copies_are_other_classes(self):
        campaign = {"andariel", "duriel", "mephisto", "diablo", "baalcrab"}
        copies = {name + "Map" for name in campaign}
        monsters = {row["Id"] for row in lab.read_rows(lab.ROOT, "monstats")}
        self.assertTrue(copies <= monsters)
        classes = {name: self.names.index(name) for name in campaign | copies}
        self.assertEqual(len(set(classes.values())), 10)
        for row in lab.read_rows(lab.ROOT, "levels"):
            if row["Id"].isdigit() and 171 <= int(row["Id"]) <= 223:
                listed = {value for key, value in row.items() if key.startswith(("mon", "nmon", "umon"))}
                self.assertFalse(listed & (campaign | copies), row["Id"])
        for level, bosses in self.encounters.items():
            self.assertFalse({self.names[b] for b in bosses if b} & (campaign | copies), level)

    def test_expected_shards_per_clear_rise_with_tier_and_players(self):
        population = lab.CLEAR_DEFAULTS
        for nearby in (False, True):
            by_tier = [[lab.expected_shards_per_clear(self.rows, tier, p, nearby, 8, population) for p in lab.PLAYERS]
                       for tier in lab.TIERS]
            for tier_values in by_tier:
                self.assertEqual(tier_values, sorted(tier_values))
            for players in range(4):
                column = [values[players] for values in by_tier]
                self.assertEqual(column, sorted(column))
        # P1: the completion roll plus every kill's own rate
        t1 = lab.expected_shards_per_clear(self.rows, 1, 1, False, 8, population)
        self.assertEqual(t1, F(599, 50000) + 25 * F(1, 5000) + 12 * F(1, 1000) + F(1, 200) + F(1, 10))


if __name__ == "__main__":
    unittest.main()


class PinnacleGates(unittest.TestCase):
    """BRODIABLO/Diablo#916: the pinnacle encounters' gates, classes and once-only completions."""

    HEADER = (lab.ROOT / "plugin" / "common" / "soul_shard_drop.h").read_text(encoding="utf-8")

    @classmethod
    def setUpClass(cls):
        cls.rows = lab.load_tcs(lab.ROOT)
        monstats = lab.read_rows(lab.ROOT, "monstats")
        cls.names = [row["Id"] for row in monstats if row["Id"] != "Expansion"]

    def test_the_pinnacle_targets_are_the_revised_p1_odds(self):
        self.assertEqual({key: lab.TARGETS[source] for key, source in lab.PINNACLE_GATES.items()},
                         {"MiniUber": F(1, 10), "Tristram": F(1, 4), "Clone": F(1, 2), "Rathma": F(1, 2), "Lucion": F(1, 2)})

    def test_a_fifty_percent_gate_names_the_shard_directly(self):
        for key in ("Clone", "Rathma", "Lucion"):
            self.assertEqual(self.rows[f"Soul Gate {key}"].entries, (("sfg", 16),))
            self.assertFalse([name for name in self.rows if name.startswith(f"Soul Pay {key} ")])
        for key in ("MiniUber", "Tristram"):
            self.assertEqual(self.rows[f"Soul Gate {key}"].entries, ((f"Soul Pay {key} 1", 16),))

    def test_each_pinnacle_class_in_the_header_is_the_named_monster(self):
        for header_name, mon_id in (("UberIzualClass", "uberizual"), ("UberAndarielClass", "uberandariel"),
                                    ("UberDurielClass", "uberduriel"), ("UberMephistoClass", "ubermephisto"),
                                    ("UberDiabloClass", "uberdiablo"), ("UberBaalClass", "uberbaal"),
                                    ("DiabloCloneClass", "uberdiablonew"), ("RathmaBoneCloneClass", "rathmaBoneClone"),
                                    ("RathmaPoisonCloneClass", "rathmaPoisonClone"), ("LucionClass", "Lucion")):
            index = self.names.index(mon_id)
            self.assertRegex(self.HEADER, rf"\b{header_name} = {index}\b", header_name)

    def test_the_first_rathma_forms_and_the_other_diablo_rows_are_not_pinnacle_classes(self):
        for mon_id in ("rathmaBone", "rathmaPoison", "diabloclone", "diabloMap", "LucionControl"):
            self.assertNotRegex(self.HEADER, rf"Class = {self.names.index(mon_id)}\b", mon_id)

    def test_pinnacle_odds_scale_with_players_and_never_exceed_one_shard(self):
        for key, source in lab.PINNACLE_GATES.items():
            target = lab.TARGETS[source]
            for players, multiplier in zip(lab.PLAYERS, (F(1), F(32, 21), F(16, 9), F(32, 17))):
                with self.subTest(gate=key, players=players):
                    items = lab.distribution(self.rows, f"Soul Gate {key}", lab.exponent(players), cap=1)
                    self.assertEqual(items, {lab.Drop(): 1 - target * multiplier, lab.Drop(shards=1): target * multiplier})
