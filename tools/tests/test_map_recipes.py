"""#2375: PD2's map recipes (188 of its 191 rows) on the native mXX maps, with PD2R's stat ids and the #1400 fortify rule."""
import re
import unittest

import data_tables

OPEN_TYPES = {"useitem", "usetype"}
STATS = {"414", "511", "402"}  # corruptor, heroic, treacherous (PD2 361, 458, 276)


class MapRecipeTests(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        rows = data_tables.rows("cubemain")
        i = next(k for k, r in enumerate(rows) if r["description"] == "t1 map upgrade mag to rare")
        self.block = [r for r in rows[i:] if not r["description"].endswith("(key)")]  # pd2rX's rune downgrades follow (#1553)
        self.rows = [r for r in self.block if r["output"] and r["input 1"]]
        known = {r["code"] for r in data_tables.rows("misc")} | {r["Code"] for r in data_tables.rows("itemtypes")}
        self.known = known | OPEN_TYPES
        self.props = {r["code"] for r in data_tables.rows("properties")}

    def desc(self, part):
        return [r for r in self.rows if part in r["description"]]

    def test_the_block_is_pd2s_rows_minus_the_three_fortify_refusals(self):
        assert len(self.block) == 191  # the 3-gem refusal stands before the generic rerolls (#3608)
        assert len([r for r in self.block if r["op"] == "30"]) == 24  # 16 ear (normal and unique), 3 iwss, 2 gem, heroed, corrupt and the unique map's shard

    def test_inputs_and_outputs_are_valid_codes(self):
        for r in self.rows:
            for k in range(1, 8):
                c = r[f"input {k}"].strip('"').split(",")[0]
                assert not c or c in self.known, (r["description"], c)
            assert r["output"].strip('"').split(",")[0] in self.known, r["description"]
            for k in range(1, 6):
                m = r[f"mod {k}"]
                assert not m or m in self.props, (r["description"], m)

    def test_no_pd2_t_code_is_left_and_uniques_use_the_m_codes(self):
        for r in self.block:
            for k in ("input 1", "input 2", "input 3", "output"):
                assert not re.match(r'"?t5[1-8],', r[k]), (r["description"], r[k])
        outs = sorted(r["output"] for r in self.block if r["description"].startswith(("t1 > ", "t2 > ", "t3 > ")))
        assert sorted(set(outs)) == [f'"m{n},uni"' for n in range(33, 41)]

    def test_a_corrupted_map_from_a_low_area_can_become_the_unique_map(self):  # #3883: D2R skips a unique above the item's level
        levels = {r["code"]: int(r["lvl"]) for r in data_tables.rows("uniqueitems") if re.fullmatch(r"m\d\d", r["code"])}
        outs = [r for r in self.block if r["output"].endswith(',uni"')]
        assert len(outs) == 24
        for r in outs:  # `lvl` makes the map at that level; `ilvl` alone copies the old map's, 67 and up in Hell's Act 1
            assert int(r["lvl"] or 0) >= levels[r["output"].strip('"').split(",")[0]], r["description"]

    def test_stat_ids_are_pd2rs(self):
        ops = [r for r in self.block if r["op"] in ("16", "18")]
        assert len(ops) == 122 and {r["param"] for r in ops} == STATS
        assert {r["param"] for r in ops if "heroed" in r["description"]} == {"511"}
        assert {r["param"] for r in ops if "ear" in r["description"]} == {"402"}

    def test_numinputs_is_the_summed_qty(self):
        for r in self.rows:
            if r["op"] == "30":
                continue
            ins = [r[f"input {k}"].strip('"') for k in range(1, 8) if r[f"input {k}"]]
            want = sum(int(m.group(1)) if (m := re.search(r"qty=(\d+)", i)) else 1 for i in ins)
            assert int(r["numinputs"]) == want, r["description"]

    def test_any_map_recipes_reach_every_map(self):  # #3738: `cmap` holds the T1-T3 types only, so they skipped T4 and T5
        types = {r["Code"]: r for r in data_tables.rows("itemtypes") if r["Code"]}

        def parents(code):
            row = types.get(code)
            return {code} | parents(row["Equiv1"]) | parents(row["Equiv2"]) if row else set()

        maps = [r for r in data_tables.rows("misc") if re.fullmatch(r"m\d\d", r["code"])]
        assert len(maps) == 40
        for r in maps:
            assert "map" in parents(r["type"]) | parents(r["type2"]), r["code"]
        first = [r["input 1"].strip('"').split(",")[0] for r in self.block]
        assert "cmap" not in first and first.count("map") == 35  # PD2's word; the 3-gem refusal stands above the block; pd2rX adds 3 Warlock ear rows and a shard refusal

    def test_a_dungeon_map_rolls_before_its_corruption_outcomes(self):  # #3738: else the first outcome row takes every map
        shard = [r for r in self.rows if r["input 2"] == '"wss,qty=1"' and r["op"] in ("16", "18")]
        roll = next(i for i, r in enumerate(shard) if r["op"] == "18")
        outcomes = [i for i, r in enumerate(shard) if r["op"] == "16" and r["input 1"].strip('"') == "t4me"]
        assert shard[roll]["input 1"] == "map" and len(outcomes) == 10 and roll < min(outcomes)

    def inputs(self, row):
        return [row[f"input {k}"].strip('"') for k in range(1, 8) if row[f"input {k}"]]

    def test_the_imbued_orbs_take_the_maps_their_tooltips_name(self):  # pd2rX has magic maps (BRODIABLO/Diablo#1708)
        for t in (1, 2, 3):
            got = {tuple(self.inputs(r)): r["output"].strip('"') for r in self.rows if r["enabled"] == "1"}
            want = {(f"t{t}me,mag", "rune,qty=1", "ggm4,qty=1", "upma,qty=1"): "usetype,rar", (f"t{t}me,mag", "urma,qty=1"): "usetype,rar",
                    (f"t{t}me,mag,qty=1", "imma,qty=1"): "usetype,mag", (f"t{t}me,mag,qty=1", "irma,qty=1"): "usetype,mag",
                    (f"t{t}me,nor,qty=1", "irma,qty=1"): "usetype,mag"}
            self.assertEqual({k: got.get(k) for k in want}, want, f"tier {t}")

    def test_no_recipe_needs_the_same_input_on_two_lines(self):
        # #3730: core-rules' matcher gives every matching item to the first line, so such a row never matches
        # (docs/features/map-recipes.md). PD2's own spares are fine beside a `qty=N` row with the same output.
        rows = [r for r in self.rows if r["enabled"] == "1" and r["op"] != "30"]

        def kind(i):
            return i.split(",qty=")[0].split(",")[0]

        whole = {(r["output"], tuple(sorted({kind(i) for i in self.inputs(r)}))) for r in rows
                 if len({kind(i) for i in self.inputs(r)}) == len(self.inputs(r))}
        for r in rows:
            kinds = [kind(i) for i in self.inputs(r)]
            if len(set(kinds)) < len(kinds):
                self.assertIn((r["output"], tuple(sorted(set(kinds)))), whole, r["description"])

    def test_three_to_one_keeps_the_quality(self):  # #3730: three rare T1 maps made one normal map; pd2rX: magic ones too
        for t in (1, 2, 3):
            three = {self.inputs(r)[0]: r["output"].strip('"') for r in self.rows
                     if r["enabled"] == "1" and len(self.inputs(r)) == 1 and self.inputs(r)[0].startswith(f"t{t}me")}
            self.assertEqual(three, {f"t{t}me,{q},qty=3": f"t{t}me,{q}" for q in ("nor", "mag", "rar")})

    def test_the_ear_refusals_stand_directly_before_their_recipe(self):
        for i, r in enumerate(self.block):
            if r["description"].startswith("map norm + ear"):
                u, real = self.block[i + 1], self.block[i + 2]
                assert (u["op"], real["op"]) == ("30", "18") and u["input 2"] == real["input 2"] == r["input 2"], r["description"]

    def test_each_of_the_eight_ears_has_one_recipe_and_two_refusals(self):  # #1712
        for code in ("ivez", "ivea", "iveb", "ived", "iven", "ivep", "ives", "ivew"):
            rows = [r for r in self.rows if r["input 2"] == f'"{code},qty=1"']
            assert [(r["op"], r["input 1"]) for r in rows] == [
                ("30", '"map,nor"'), ("30", '"map,uni"'), ("18", "map")], code

    def test_a_unique_map_refuses_the_shard_before_the_roll(self):  # BRODIABLO/Diablo#1713: PD2's roll there marks nothing
        rows = [r for r in self.rows if r["input 1"].strip('"').split(",")[0] == "map" and r["input 2"] == '"wss,qty=1"']
        assert [(r["op"], r["input 1"]) for r in rows] == [("30", '"map,nor"'), ("30", '"map,uni"'), ("18", "map")]

    def test_the_warlock_ear_adds_its_bonuses(self):  # #1712
        (r,) = [r for r in self.rows if r["description"] == "map + ear warlock"]
        assert (r["param"], r["value"], r["numinputs"]) == ("402", "0", "2")
        assert {r[f"mod {k}"]: (r[f"mod {k} min"], r[f"mod {k} max"]) for k in range(1, 6)} == {
            "map-glob-monsterrarity": ("10", "10"), "map-glob-dropbonus": ("50", "50"), "treacherous": ("7", "7"),
            "map-mon-phys-as-extra-mag": ("8", "8"), "map-play-swing-cast": ("-10", "-10")}

    def test_treacherous_fits_the_bits_a_saved_map_holds(self):  # #1712: 8 would be cut off on save
        (stat,) = [r for r in data_tables.rows("itemstatcost") if r["Stat"] == "treacherous"]
        top = (1 << int(stat["Save Bits"])) - 1 - int(stat["Save Add"] or 0)
        assert stat["Save Bits"] == "3", "widening it misreads every saved map that already has the stat"
        for r in self.rows:
            for k in range(1, 6):
                if r[f"mod {k}"] == "treacherous":
                    assert 0 < int(r[f"mod {k} max"]) <= top, r["description"]

    def test_anya_sells_upmp_and_fort_like_pd2(self):
        misc = {r["code"]: r for r in data_tables.rows("misc")}
        for code, price in (("upmp", "200000"), ("fort", "15000")):
            r = misc[code]
            assert (r["AnyaMin"], r["AnyaMax"], r["cost"], r["spawnable"]) == ("1", "1", price, "1"), code

    def test_fortify_takes_one_map_of_any_quality(self):  # #1400
        rows = [r for r in self.rows if r["description"].startswith("fortify")]
        assert not [r for r in rows if r["op"] == "30"]
        assert [r["input 1"] for r in rows] == ['"t1me,qty=1"', '"t2me,qty=1"', '"t3me,qty=1"', '"t5me"']

    def test_heroic_corrupt_and_ear_rows_take_every_map_tier(self):  # BRODIABLO/Diablo#1713: PD2's `map`, not `cmap`
        equiv = {r["Code"]: (r["Equiv1"], r["Equiv2"]) for r in data_tables.rows("itemtypes")}

        def types(code):
            return {code}.union(*(types(e) for e in equiv.get(code, ()) if e))

        maps = [r for r in data_tables.rows("misc") if re.fullmatch(r"m\d\d", r["code"])]
        assert {r["type"] for r in maps} == {"t1m", "t2m", "t3m", "t4m", "t5m"}
        assert all("map" in types(r["type"]) | types(r["type2"]) for r in maps)
        # the Tier 4 and 5 tier types keep no parent, so their affix lists stay their own (PD2's itemtypes)
        assert equiv["t4m"] == ("", "") and equiv["t5m"] == ("", "")
        for part in ("map heroed", "map corrupt", " + ear ", "stackable maps"):
            rows = self.desc(part)
            assert rows and all(r["input 1"].strip('"').split(",")[0] == "map" for r in rows), part
