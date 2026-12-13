"""#947: the encounter placement files agree with the level ids, and every consumer lookup finds its placement."""
import unittest
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PLUGIN = ROOT / "plugin"
FILES = sorted((PLUGIN / "placements").glob("*.cpp"))


def parse():
    bindings, places = {}, {}
    for f in FILES:
        text = f.read_text(encoding="utf-8")
        for enc, level, target, source in re.findall(r'\{"(\w+)", (\d+), (\d+), Source::(\w+),', text):
            assert enc not in bindings, enc
            bindings[enc] = (int(level), int(target), source, f.name)
        for enc, pid in re.findall(r'\{"(\w+)", "([\w-]+)", ', text):
            assert (enc, pid) not in places, (enc, pid)
            places[(enc, pid)] = f.name
    return bindings, places


# The native 2.5D Dclone test level (#2321, #2328): it holds PD2 137 in merge/ids-levels.tsv since the map levels follow it (#2372)
NATIVE_TEST = {"dclonefort": 170}


def level_ids():
    out = {}
    for line in (ROOT / "merge/ids-levels.tsv").read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("# "):
            out[int(line.split("\t")[1]) if line.split("\t")[1] != "-" else -1] = line.startswith("+")
    return out


class PlacementsTests(unittest.TestCase):
    def test_every_level_is_a_real_or_reserved_id_and_private_targets_are_new(self):
        bindings, _ = parse()
        ids = level_ids()
        for enc, (level, target, source, _f) in bindings.items():
            if enc in NATIVE_TEST:
                assert level == target == NATIVE_TEST[enc] and source == "Vanilla" and level in ids, enc
                continue
            assert level in ids and target in ids, enc
            if source in ("Private",):
                assert target >= 145 and ids[target], enc  # a reserved private id, a `+` line
            else:
                assert not ids[target], enc  # D2R's own area


    def test_private_levels_are_reserved_once(self):
        bindings, _ = parse()
        private = [t for (_l, t, s, _f) in bindings.values() if s in ("Private",)]
        # 145-151 are Cartographer's arenas; an encounter that moved to its native level (#2369) leaves its id unused
        assert len(private) == len(set(private)) and set(private) <= set(range(145, 152))


    def test_every_consumer_lookup_has_a_placement(self):
        bindings, places = parse()
        for f in list((PLUGIN / "core-events").rglob("*.cpp")) + list((PLUGIN / "core-rules").rglob("*.cpp")):
            text = f.read_text(encoding="utf-8")
            for enc in re.findall(r'placements::LevelOf\("(\w+)"\)', text):
                assert enc in bindings, (f.name, enc)
            for enc, pid in re.findall(r'placements::(?:SpotOf|Need|Find)\("(\w+)", "([\w-]+)"\)', text):
                assert (enc, pid) in places, (f.name, enc, pid)


    def test_rathma_places_are_pd2s_spots_on_the_native_levels(self):
        """#2369: Rathma's levels are PD2's 161-163 at PD2's offsets, so the places are PD2's own world subtiles (port #525)."""
        bindings, places = parse()
        assert [bindings[f"rathma{n}"][:3] for n in (1, 2, 3)] == [(224, 224, "Vanilla"), (225, 225, "Vanilla"), (226, 226, "Vanilla")]
        text = (PLUGIN / "placements/rathma.cpp").read_text(encoding="utf-8")
        pl = {(e, i): (int(x), int(y)) for e, i, x, y in re.findall(r'\{"(rathma\d)", "(\w+)", (\d+), (\d+), ', text)}
        assert pl[("rathma1", "boss0")] == (0x476c, 0x35bf) and pl[("rathma2", "boss0")] == (0x47d3, 0x394b)
        assert pl[("rathma3", "boss0")] == (0x4e97, 0x1403) and pl[("rathma3", "boss1")] == (0x4e9d, 0x1403)
        assert pl[("rathma1", "next")] == (18284, 13759) and pl[("rathma2", "next")] == (18387, 14667)  # death portals
        rows = {r.split("	")[2]: r.split("	") for r in (ROOT / "files/data/global/excel/levels.txt").read_text(
            encoding="latin-1").splitlines()[1:] if r}
        head = (ROOT / "files/data/global/excel/levels.txt").read_text(encoding="latin-1").splitlines()[0].split("	")
        for n, level in ((1, 224), (2, 225), (3, 226)):
            r = dict(zip(head, rows[str(level)]))
            x0, y0 = int(r["OffsetX"]) * 5, int(r["OffsetY"]) * 5
            for (e, _i), (x, y) in pl.items():
                if e == f"rathma{n}":
                    assert x0 <= x < x0 + int(r["SizeX"]) * 5 and y0 <= y < y0 + int(r["SizeY"]) * 5, (e, _i)
        assert ("rathma3", "portal2") in places and ("rathma1", "portal1") not in places


    def test_each_dclone_level_has_one_placement_owner(self):
        """#2328: placements/dclone.cpp places level 170's units, and no placements lookup owns level 145 (Cartographer's arena, retired #2377)."""
        _, places = parse()
        assert not [k for k in places if k[0] == "dclone"]
        text = (PLUGIN / "placements/dclone.cpp").read_text(encoding="utf-8")
        fort = {i: (int(x), int(y), int(a)) for i, x, y, a in
                re.findall(r'\{"dclonefort", "(\w+)", (\d+), (\d+), 0, 0, (\d+)\}', text)}
        assert fort["centre"][:2] == (15129, 6548) and not any(v[2] for v in fort.values())
        assert ("dclonefort", "arrival") not in places  # #3179: keep the native DS1 spawn
        # #2369: the fight units are the shipped DS1's own presets (Act IV monpreset 29-34), so no place spawns one
        assert "DcloneRoom" not in (ROOT / "plugin/core-events/map_events.cpp").read_text(encoding="utf-8")
        assert (ROOT / "files/data/global/tiles/pd2r25d/uberdiablolvl.ds1").is_file()


    def test_no_consumer_hard_codes_a_bound_level_id(self):
        """A bound level number (133-136, 145-151, the native uber levels 170, 220, 224-228) in code that is not a placements lookup fails."""
        bound = {133, 134, 135, 136, 145, 146, 147, 148, 149, 150, 151, 170, 220, 224, 225, 226, 227, 228}
        # Lines naming these numbers for another reason: table data keyed by other ids, comments, stat/skill/AI rows.
        allowed = {("map_bosses.cpp", "{159, PlaceholderA"), ("map_events.cpp", "{144, 200}"), ("map_stats.cpp", "{460, Route"),
                   ("map_stats.cpp", "{177, {178}}"), ("map_stats.cpp", "{179, {180}}"), ("map_stats.cpp", "MapState = 244"),
                   ("map_stats.cpp", "FirstMapLevel = 138"), ("map_stats.cpp", "fixed[] ="), ("unique_map_drops.cpp", "FirstMapLevel = 138"),
                   ("prime_minions.cpp", "AiRows"), ("prime_minions.cpp", "AI rows"), ("uber_entry.cpp", "StatUberTier"),
                   ("uber_entry.cpp", "133, 134, 135, 136, 137, 176"),
                   ("lucion_ai.cpp", "StateInvis = 146"), ("map_events.cpp", "GheedMonster = 147"), ("gheed_store.cpp", "GheedClass = 147"),
                   ("uber_entry.cpp", "14,  151, 158"), ("uber_entry.cpp", "no level 170 DS1 installed"), ("uber_scaling.cpp", "AllSkills = 127"),
                   ("megademon_ai.cpp", "StateArmageddon = 145"), ("native_unique.cpp", "MaterialBossesC, std::size(MaterialBossesC), 150"),
                   ("map_open.cpp", "{LucionChest, 133, 80}"),
                   ("native_unique.cpp", "{212, 834, 241}")}
        bad = []
        for f in (PLUGIN / "core-events").rglob("*.cpp"):
            for n, line in enumerate(f.read_text(encoding="utf-8").splitlines(), 1):
                code = line.split("//")[0]
                if re.search(r"0x|rva::|(PartReg|CountersReg) \w+\(", code):
                    continue
                if any(int(m) in bound for m in re.findall(r"(?<![\w.])(\d{3})(?![\w.])", code)):
                    if not any(f.name == a and b in line for a, b in allowed) and not re.search(r"\{\d+, PlaceholderA", code):
                        bad.append(f"{f.name}:{n}: {line.strip()}")
        assert not bad, bad
