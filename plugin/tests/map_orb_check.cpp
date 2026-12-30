// Host check of common/map_orb.h (BRODIABLO/Diablo#1493, #1494): the refusals, the tooltip lines, and every orb and map
// material on every map of the committed misc.txt and cubemain.txt.
#include "corruption_lines.h"
#include "map_orb.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using namespace pd2rx::orb;
namespace lines = pd2::corruption_lines;

static int g_fail = 0;
static void Check(bool ok, const std::string& name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name.c_str());
	g_fail += ok ? 0 : 1;
}

static std::filesystem::path g_exe;
static auto Read(const char* name) -> std::string {
	for (auto dir = g_exe.parent_path(); !dir.empty() && dir != dir.parent_path(); dir = dir.parent_path()) {
		if (const auto path = dir / "files/data/global/excel" / name; std::filesystem::exists(path)) {
			std::ifstream in(path, std::ios::binary);
			std::stringstream s;
			s << in.rdbuf();
			return s.str();
		}
	}
	return {};
}

static auto Split(std::string_view cell) -> std::vector<std::string> {
	std::vector<std::string> out(1);
	for (const char c : cell) {
		if (c == ',') {
			out.emplace_back();
		} else if (c != '"') {
			out.back() += c;
		}
	}
	return out;
}

// "m01" as the game holds a code: space padded, first character in the low byte
static auto CodeOf(std::string text) -> uint32_t {
	text.resize(4, ' ');
	uint32_t code = 0;
	for (int i = 3; i >= 0; --i) {
		code = code << 8 | static_cast<uint8_t>(text[i]);
	}
	return code;
}

static auto Quality(const std::string& name) -> int { return name == "nor" ? Normal : name == "mag" ? Magic : name == "rar" ? Rare : 0; }

// The rows of `orbCode` whose first input is one of `types`, as the plugin reads them off the compiled records
static auto RowsFor(const lines::Table& cube, const std::set<std::string>& types, const std::string& orbCode) -> std::vector<Row> {
	const bool bonus = IsBonus(CodeOf(orbCode));
	std::vector<Row> rows;
	for (const auto& r : cube.rows) {
		const auto cell = [&](const char* name) { return lines::Table::Cell(r, cube.Column(name)); };
		if (lines::Number(cell("enabled")) != 1 || lines::Number(cell("numinputs")) != 2 || Split(cell("input 2"))[0] != orbCode) {
			continue;
		}
		const auto in = Split(cell("input 1"));
		const auto out = Split(cell("output"));
		const bool refuses = bonus && lines::Number(cell("op")) == pd2rx::shard::OpRefuse;
		if (types.count(in[0]) == 0 || (!refuses && (out[0] != (bonus ? "useitem" : "usetype") || (bonus && lines::Number(cell("op")) != 0)))) {
			continue;
		}
		Row row {.refuses = refuses};
		for (const auto& part : in) {
			row.in = Quality(part) != 0 ? Quality(part) : row.in;
		}
		for (const auto& part : out) {
			row.out = Quality(part) != 0 ? Quality(part) : row.out;
		}
		rows.push_back(row);
	}
	return rows;
}

struct Recipe {
	const char* orb;
	std::map<int, int> makes;  // input quality -> output quality
	Refusal otherwise;
};

static auto Line(char colour, const char* text) -> std::string { return Coloured(colour, text); }

int main(int argc, char** argv) {
	g_exe = std::filesystem::absolute(argc > 0 ? argv[0] : ".");
	using pd2rx::shard::Gold, pd2rx::shard::White, pd2rx::shard::Red;

	const Row magic {Normal, Magic}, reroll {Magic, Magic}, rare {Normal, Rare}, upgrade {Magic, Rare}, again {Rare, Rare}, scour {Rare, Normal};
	const auto text = [](const Row& row, bool fortified = false, bool stacked = false) {
		Facts facts {.orbCode = Arcane, .code = Code("m01 "), .quality = row.in, .fortified = fortified, .stacked = stacked};
		return TargetText({Refusal::None, &row}, facts);
	};
	const std::string lost = "\n" + Line(Red, "Current bonuses are lost");
	const std::string randomMagic = "\n" + Line(White, "Random magic bonuses"), randomRare = "\n" + Line(White, "Random rare bonuses");
	const std::string stack = "\n" + Line(White, "Uses one map from this stack");
	Check(text(magic) == Line(Gold, "Click to make this map magic") + randomMagic, "Arcane on a normal map");
	Check(text(reroll) == Line(Gold, "Click to reroll this map") + randomMagic + lost, "Arcane on a magic map");
	Check(text(rare) == Line(Gold, "Click to make this map rare") + randomRare, "Zakarum");
	Check(text(upgrade) == Line(Gold, "Click to make this map rare") + randomRare + lost, "Angelic");
	Check(text(again) == Line(Gold, "Click to reroll this map") + randomRare + lost, "Horadrim");
	Check(text(scour) == Line(Gold, "Click to make this map normal") + lost, "Destruction");
	Check(text(magic, true) == Line(Gold, "Click to make this map magic") + randomMagic + lost, "a fortified normal map loses its bonuses, Arcane");
	Check(text(rare, true) == Line(Gold, "Click to make this map rare") + randomRare + lost, "a fortified normal map loses its bonuses, Zakarum");
	Check(text(magic, false, true) == Line(Gold, "Click to make this map magic") + randomMagic + stack, "the stack line");
	Check(text(reroll, false, true) == Line(Gold, "Click to reroll this map") + randomMagic + stack + lost, "the stack line stays with the white ones");
	Check(Description() == Line(Grey, "Right-click, then click a map to use it"), "the orb's description");
	Check(ArmedText() == Line(Gold, "Now click a map") + "\n" + Line(White, "Shift + click to keep using it"), "the armed orb");

	const std::pair<Refusal, const char*> refusals[] {
		{Refusal::NeedsNormal, "Needs a normal map"}, {Refusal::NeedsMagic, "Needs a magic map"}, {Refusal::NeedsRare, "Needs a rare map"},
		{Refusal::NeedsNormalOrMagic, "Needs a normal or magic map"}, {Refusal::NeedsMagicOrRare, "Needs a magic or rare map"},
		{Refusal::Corrupted, "Corrupted maps cannot be changed"}, {Refusal::Mirrored, "Mirrored items cannot be changed"},
		{Refusal::NoRoom, "No room for the new map"}, {Refusal::Locked, "Unlock this inventory row to use this"},
		{Refusal::WrongMap, "This does not work on this map"}, {Refusal::NotMap, "This only works on maps"}};
	for (const auto& [refusal, line] : refusals) {
		Check(TargetText({refusal}, {}) == Line(Red, line), line);
	}

	const std::vector<Row> arcane {reroll, magic};
	const auto refused = [&](Facts facts) { return MakePlan(arcane, facts).refusal; };
	const Facts map {.orbCode = Arcane, .code = Code("m01 "), .quality = Normal};
	Facts facts = map;
	Check(refused(facts) == Refusal::None && MakePlan(arcane, facts).row == &arcane[1], "the row of the map's quality");
	facts.code = Code("rin ");
	Check(refused(facts) == Refusal::NotMap, "a ring is no map");
	facts = map, facts.mirrored = true, facts.corrupted = true;
	Check(refused(facts) == Refusal::Mirrored, "a mirrored map, the Cube's rule");
	facts = map, facts.corrupted = true;
	Check(refused(facts) == Refusal::Corrupted, "a corrupted map");
	facts = map, facts.quality = 7;
	Check(refused(facts) == Refusal::WrongMap, "a unique map");
	Check(MakePlan({}, map).refusal == Refusal::WrongMap, "a map no row takes");

	// Fortification and the Catalyst Shard (#1494)
	const Row any {}, noNormal {.in = Normal, .refuses = true};
	const Facts fortMap {.orbCode = Fortification, .code = Code("m01 "), .quality = Normal};
	const Facts eventMap {.orbCode = Catalyst, .code = Code("m01 "), .quality = Magic};
	const auto bonusText = [&](Facts f) { return TargetText({Refusal::None, &any}, f); };
	Check(bonusText(fortMap) == Line(Gold, "Click to fortify this map") + "\n" + Line(White, "Fortified; Players have +30% velocity"), "Fortification's lines");
	Check(bonusText(eventMap) == Line(Gold, "Click to add a random event") + "\n" + Line(White, "Map contains a random event"), "the Catalyst Shard's lines");
	Facts piece = fortMap;
	piece.stacked = true;
	Check(bonusText(piece) == bonusText(fortMap) + stack, "a material's stack line, no red line");
	Check(TargetText({Refusal::AlreadyFortified}, {}) == Line(Red, "Already fortified"), "Already fortified");
	Check(TargetText({Refusal::AlreadyHasEvent}, {}) == Line(Red, "Already has a random event"), "Already has a random event");
	Check(TargetText({Refusal::NormalNoEvent}, {}) == Line(Red, "Normal maps cannot have a random event"), "Normal maps cannot have a random event");
	const auto bonus = [](const std::vector<Row>& rows, Facts f) { return MakePlan(rows, f).refusal; };
	Facts use = fortMap;
	use.corrupted = true;
	Check(bonus({any}, use) == Refusal::None, "a corrupted map takes Fortification");
	use.fortified = true;
	Check(bonus({any}, use) == Refusal::AlreadyFortified, "a second Fortification");
	use = fortMap, use.mirrored = true;
	Check(bonus({any}, use) == Refusal::Mirrored, "a mirrored map takes no material");
	use = eventMap, use.corrupted = true;
	Check(bonus({noNormal, any}, use) == Refusal::None, "a corrupted magic map takes the shard");
	use.forcedEvent = 63;
	Check(bonus({noNormal, any}, use) == Refusal::AlreadyHasEvent, "a second Catalyst Shard");
	use = eventMap, use.quality = Normal;
	Check(bonus({noNormal, any}, use) == Refusal::NormalNoEvent, "a normal map takes no event");
	use = piece, use.otherStats = true;
	Check(bonus({any}, use) == Refusal::WrongMap, "a stack with a stat a split would lose");
	use = piece, use.forcedEvent = 63;
	Check(bonus({any}, use) == Refusal::None, "a stack with a forced event can be fortified");

	const std::string cubeText = Read("cubemain.txt"), miscText = Read("misc.txt");  // the tables point into these
	const lines::Table cube = lines::ParseTable(cubeText), misc = lines::ParseTable(miscText);
	const int codeAt = misc.Column("code"), type = misc.Column("type"), type2 = misc.Column("type2");
	const Recipe recipes[] {{"irma", {{Normal, Magic}, {Magic, Magic}}, Refusal::NeedsNormalOrMagic},
	                        {"irra", {{Normal, Rare}}, Refusal::NeedsNormal},
	                        {"urma", {{Magic, Rare}}, Refusal::NeedsMagic},
	                        {"rrra", {{Rare, Rare}}, Refusal::NeedsRare},
	                        {"scou", {{Magic, Normal}, {Rare, Normal}}, Refusal::NeedsMagicOrRare}};
	int maps = 0, taken = 0, bonusWrong = 0, fortMaps = 0, eventMaps = 0;
	std::set<std::string> wrong;
	for (const auto& r : misc.rows) {
		const std::string code(lines::Table::Cell(r, codeAt));
		if (code.size() != 3 || !pd2::mapstack::IsMapCode(CodeOf(code))) {
			continue;
		}
		++maps;
		const std::set<std::string> types {std::string(lines::Table::Cell(r, type)), std::string(lines::Table::Cell(r, type2))};
		// tiers 1 to 3 have the recipes; tier 4 and the boss maps have none
		const bool tiered = types.count("t1me") + types.count("t2me") + types.count("t3me") != 0;
		taken += tiered ? 1 : 0;
		for (const Recipe& recipe : recipes) {
			const auto rows = RowsFor(cube, types, recipe.orb);
			for (const int quality : {Normal, Magic, Rare}) {
				Facts f {.orbCode = CodeOf(recipe.orb), .code = CodeOf(code), .quality = quality};
				const Plan plan = MakePlan(rows, f);
				const auto makes = recipe.makes.find(quality);
				const bool ok = !tiered ? plan.refusal == Refusal::WrongMap
				                : makes == recipe.makes.end() ? plan.refusal == recipe.otherwise
				                                              : plan.refusal == Refusal::None && plan.row->out == makes->second;
				if (!ok) {
					wrong.insert(code + " " + recipe.orb + " " + std::to_string(quality));
				}
			}
		}
		// Fortification: tiers 1 to 3 and the unique maps, any quality. Catalyst Shard: tiers 1 to 3, not normal ones
		const bool unique = types.count("t5me") != 0;
		fortMaps += tiered || unique ? 1 : 0;
		eventMaps += tiered ? 1 : 0;
		for (const char* material : {"fort", "iwss"}) {
			const bool fort = CodeOf(material) == Fortification;
			const auto rows = RowsFor(cube, types, material);
			for (const int quality : {Normal, Magic, Rare, 7}) {
				Facts f {.orbCode = CodeOf(material), .code = CodeOf(code), .quality = quality};
				const Refusal want = !(tiered || (fort && unique)) ? Refusal::WrongMap
				                     : !fort && quality == Normal ? Refusal::NormalNoEvent
				                                                  : Refusal::None;
				if (MakePlan(rows, f).refusal != want) {
					++bonusWrong;
					std::printf("      wrong: %s %s %d\n", code.c_str(), material, quality);
				}
			}
		}
	}
	Check(bonusWrong == 0 && fortMaps > eventMaps && eventMaps > 0,
	      "every material on every map gives its recipe or its refusal (" + std::to_string(fortMaps) + " maps fortify, " + std::to_string(eventMaps) + " take an event)");
	for (const auto& w : wrong) {
		std::printf("      wrong: %s\n", w.c_str());
	}
	Check(maps == 40 && taken > 0 && wrong.empty(),
	      "every orb on every map gives its recipe or its refusal (" + std::to_string(maps) + " maps, " + std::to_string(taken) + " with recipes)");
	std::printf("%d failure(s)\n", g_fail);
	return g_fail != 0;
}
