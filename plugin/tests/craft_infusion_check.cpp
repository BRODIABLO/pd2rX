// Host check of common/craft_infusion.h and common/bonus_text.h (BRODIABLO/Diablo#1496): the refusals, the tooltip lines, the
// new item level, and the wording of every bonus the infusion rows of the committed cubemain.txt guarantee.
#include "craft_infusion.h"
#include "item_notes/tables.h"
#include "larzuk_sockets.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using namespace pd2rx::craft;
namespace bonus = pd2rx::bonus;
namespace lines = pd2::corruption_lines;
namespace notes = pd2rx::item_notes;

static int g_fail = 0;
static void Check(bool ok, const std::string& name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name.c_str());
	g_fail += ok ? 0 : 1;
}

static std::filesystem::path g_data;  // files/data
static auto Read(const std::filesystem::path& path) -> std::string {
	std::ifstream in(path, std::ios::binary);
	std::stringstream s;
	s << in.rdbuf();
	return s.str();
}
static auto Excel(const char* name) -> std::string { return Read(g_data / "global/excel" / name); }

// Key -> English text, off the string tables' own layout: one field a line, "Key" before "enUS"
static auto Strings() -> std::map<std::string, std::string> {
	std::map<std::string, std::string> out;
	for (const auto& file : std::filesystem::directory_iterator(g_data / "local/lng/strings")) {
		if (file.path().extension() != ".json") {
			continue;
		}
		std::istringstream in(Read(file.path()));
		std::string key;
		for (std::string line; std::getline(in, line);) {
			const auto value = [&](std::string_view field) -> std::string {
				const size_t at = line.find(field), end = line.rfind('"');
				return at == std::string::npos || end <= at + field.size() ? std::string {} : line.substr(at + field.size(), end - at - field.size());
			};
			if (line.find("\"Key\": \"") != std::string::npos) {
				key = value("\"Key\": \"");
			} else if (line.find("\"enUS\": \"") != std::string::npos) {
				out.emplace(key, value("\"enUS\": \""));
			}
		}
	}
	return out;
}

static auto L(char code, const std::string& text) -> std::string { return "\xEE\x81\xBE" + std::string(1, code) + text; }

int main(int, char** argv) {
	for (auto dir = std::filesystem::absolute(argv[0]).parent_path(); !dir.empty() && dir != dir.parent_path(); dir = dir.parent_path()) {
		if (std::filesystem::exists(dir / "files/data/global/excel/cubemain.txt")) {
			g_data = dir / "files/data";
			break;
		}
	}
	const std::string properties = Excel("properties.txt"), stats = Excel("itemstatcost.txt");
	const bonus::Table words = bonus::Parse(properties, stats, Excel("skills.txt"), Excel("skilldesc.txt"));
	const auto strings = Strings();
	const auto word = [&](const std::string& key) {
		const auto at = strings.find(key);
		return at != strings.end() ? at->second : std::string {};
	};
	std::map<std::string, int, std::less<>> ids;  // properties.txt rows as the game numbers them
	{
		const lines::Table t = lines::ParseTable(properties);
		for (const auto& r : t.rows) {
			if (lines::Table::Cell(r, 0) != "Expansion") {
				ids.emplace(std::string(lines::Table::Cell(r, t.Column("code"))), static_cast<int>(ids.size()));
			}
		}
	}
	const auto mod = [&](const char* code, int min, int max, int param = 0, int chance = 0) {
		return Mod {.property = ids.at(code), .param = param, .min = min, .max = max, .chance = chance};
	};
	const auto text = [&](const Mod& m) { return bonus::Line(words, m, word).value_or("(none)"); };

	// The wording, one of each way the game writes a bonus
	const std::pair<Mod, const char*> written[] {{mod("gethit-skill", 5, 4, 44), "5% Chance to cast level 4 Frost Nova when struck"},
	                                             {mod("pierce", 10, 15), "+10-15% Chance to Pierce"},
	                                             {mod("att", 100, 150), "+100-150 to Attack Rating"},
	                                             {mod("cast2", 10, 10), "+10% Faster Cast Rate"},
	                                             {mod("knock", 1, 1), "Knockback"},
	                                             {mod("red-dmg", 2, 5), "Physical Damage Taken Reduced by 2-5"},
	                                             {mod("red-dmg%", 4, 6), "Physical Damage Taken Reduced by 4-6%"},
	                                             {mod("curse-res", 15, 25), "15-25% Reduced Curse Duration"},
	                                             {mod("all-stats", 4, 8), "+4-8 to all Attributes"},
	                                             {mod("res-all", 5, 10), "All Resistances +5-10"},
	                                             {mod("dmg-min", 2, 4), "+2-4 to Minimum Damage"},
	                                             {mod("dmg-max", 2, 4), "+2-4 to Maximum Damage"},
	                                             {mod("dmg%", 50, 80), "+50-80% Enhanced Damage"},
	                                             {mod("ac%", 30, 60), "+30-60% Enhanced Defense"},
	                                             {mod("ethereal", 1, 1), "Ethereal (Cannot be Repaired)"},
	                                             {mod("hp", -20, -10), "(none)"},
	                                             {mod("gethit-skill", 5, 0, 44), "(none)"},
	                                             {Mod {}, "(none)"},
	                                             {Mod {.property = 1'000'000, .min = 1, .max = 1}, "(none)"}};
	for (const auto& [m, line] : written) {
		Check(text(m) == line, std::string(line) + " <- " + text(m));
	}
	Check(!bonus::Line(words, mod("hp", 1, 2), [](const std::string&) { return std::string {}; }), "a string the game does not have");
	Check(!bonus::Fill("%d to %x", {"1"}) && !bonus::Fill("%d %d", {"1"}) && bonus::Fill("%i%%", {"3"}) == "3%", "an unknown field gives no line");

	// Every bonus the infusion rows guarantee
	const std::string cubeText = Excel("cubemain.txt");
	const lines::Table table = lines::ParseTable(cubeText);
	std::map<std::string, std::string> guaranteed;  // property -> its line
	std::map<std::string, std::set<std::string>> takes;  // infusion -> "type quality"
	int rows = 0, unworded = 0, unknown = 0, level = 0;
	std::vector<Row> hitpowerHelm;
	for (const auto& r : table.rows) {
		const auto cell = [&](const std::string& name) { return lines::Table::Cell(r, table.Column(name)); };
		const auto first = notes::Tokens(cell("input 1")), second = notes::Tokens(cell("input 2"));
		if (lines::Number(cell("enabled")) != 1 || lines::Number(cell("numinputs")) != 2 || first.size() < 2 || second.empty() || second[0].size() != 4) {
			continue;
		}
		const std::string infusion(second[0]);
		const uint32_t code = Code({infusion[0], infusion[1], infusion[2], infusion[3], 0});
		if (!IsInfusion(code)) {
			continue;
		}
		++rows;
		Row row {.in = first[1] == "mag" ? Magic : first[1] == "rar" ? Rare : 0, .out = cell("output") == "usetype,crf" ? Crafted : 0,
		         .level = lines::Number(cell("lvl")), .playerPercent = lines::Number(cell("plvl")), .itemPercent = lines::Number(cell("ilvl"))};
		for (char n = '1'; n <= '5'; ++n) {
			const std::string m = std::string("mod ") + n, property(cell(m));
			if (property.empty()) {
				continue;
			}
			const Mod& added = row.mods[row.count++] = mod(property.c_str(), lines::Number(cell(m + " min")), lines::Number(cell(m + " max")),
			                                               lines::Number(cell(m + " param")), lines::Number(cell(m + " chance")));
			if (bonus::Always(added)) {
				guaranteed.try_emplace(property, text(added));
				if (text(added) == "(none)") {
					++unworded;
					std::printf("FAIL  %s, %s: no wording for %s\n", infusion.c_str(), std::string(first[0]).c_str(), property.c_str());
				}
			}
		}
		takes[infusion].insert(std::string(first[0]) + " " + std::string(first[1]));
		const bool eth = first.size() > 2 && first[2] == "eth";
		const std::vector<Row> only {row};
		const Plan plan = MakePlan(only, {.material = code, .quality = row.in, .itemLevel = 80, .playerLevel = 90}, words);
		unknown += plan.refusal != Refusal::None || eth != (row.mods[row.count - 1].property == ids.at("ethereal"));
		level += plan.level == 85;
		if (infusion == "crfh" && first[0] == "helm" && !eth) {
			hitpowerHelm.push_back(row);
		}
	}
	for (const auto& [property, line] : guaranteed) {
		std::printf("      %-14s %s\n", property.c_str(), line.c_str());
	}
	Check(guaranteed.size() >= 50 && unworded == 0, std::to_string(guaranteed.size()) + " guaranteed bonuses, each with its wording");
	Check(rows > 200 && unknown == 0 && level == rows, std::to_string(rows) + " rows: each crafts, keeps ethereal and sets half and half");
	std::set<std::string> all;
	for (const char* type : {"helm", "tors", "shld", "glov", "belt", "boot", "weap", "misl", "amul", "ring"}) {
		all.insert(std::string(type) + " mag"), all.insert(std::string(type) + " rar");
	}
	Check(takes.size() == std::size(Infusions), "all seven infusions have rows");
	for (const auto& [infusion, types] : takes) {
		Check(types == all, infusion + " takes magic and rare items of ten types");
	}

	// The tooltip as the ticket writes it
	const Facts helm {.material = Code("crfh"), .quality = Rare, .itemLevel = 80, .playerLevel = 90};
	Check(hitpowerHelm.size() == 2, "a Hitpower infusion has a magic and a rare helm row");
	const auto line = [&](const Facts& f, const std::vector<Row>& of) { return TargetText(MakePlan(of, f, words), f.filled, words, word); };
	const std::string body = L('4', "Click to craft") + "\n" + L('0', "5% Chance to cast level 4 Frost Nova when struck") + "\n" +
	                         L('0', "+10-15% Chance to Pierce") + "\n" + L('0', "+100-150 to Attack Rating") + "\n" + L('0', "Plus random crafted bonuses") +
	                         "\n" + L('0', "New item level: 85") + "\n";
	Check(line(helm, hitpowerHelm) == body + L('1', "Current bonuses are lost"), "the ticket's example");
	Facts f = helm;
	f.filled = true;
	Check(line(f, hitpowerHelm) == body + L('1', "Current bonuses are lost, socketed items are lost"), "filled sockets");
	auto changed = hitpowerHelm;
	for (Row& row : changed) {
		row.mods[1].max = 30, row.mods[2].property = -1;
	}
	Check(line(helm, changed).find("+10-30% Chance to Pierce\n" + L('0', "Plus another bonus") + "\n") != std::string::npos,
	      "a changed range changes the line, a bonus with no wording says so");
	changed[0].mods[1].chance = changed[1].mods[1].chance = 50;
	Check(line(helm, changed).find("Pierce") == std::string::npos, "a bonus the row does not always give is not promised");
	Plan levelless = MakePlan(hitpowerHelm, helm, words);
	levelless.level = 0;
	Check(TargetText(levelless, false, words, word).find("New item level") == std::string::npos, "an item level this game cannot tell is left out");
	Check(IsEthereal(mod("ethereal", 1, 1), words) && !IsEthereal(mod("pierce", 1, 1), words) && !IsEthereal(Mod {}, words), "the ethereal mod is known");
	Check(Description() == L('5', "Right-click, then click a magic or rare item to craft"), "the infusion's description");
	Check(ArmedText() == L('4', "Now click a magic or rare item to craft") + "\n" + L('0', "Shift + click to keep using it"), "the armed infusion");

	// An empty throwing stack: the host takes no click, so the line says why (the game's count 0, the SDK's 0 or 1)
	namespace sockets = pd2rx::sockets;
	const std::string crafts = line(helm, hitpowerHelm), repair = L('1', "Repair this item first");
	const auto counted = [&](bool stackable, int quantity, int native) {
		return sockets::CountedText(sockets::ReadCount(stackable, quantity, native), false, crafts);
	};
	Check(counted(true, 0, 0) == repair && counted(true, 1, 0) == repair, "infusion, quantity 0: repair it first");
	Check(counted(true, 1, 1) == crafts, "infusion, quantity 1: the craft");
	Check(counted(false, 1, 0) == crafts, "infusion, an item that does not stack: the craft");
	Check(counted(true, 5, 3).empty() && counted(true, 5, -1).empty() && counted(true, 5, 0).empty(), "a count that does not read back: no line");
	Check(sockets::CountedText(sockets::Count::Empty, true, "other") == "other", "an empty stack refused for something else keeps that line");

	// The refusals
	const std::pair<Refusal, const char*> refusals[] {{Refusal::Quality, "Needs a magic or rare item"},
	                                                  {Refusal::Never, "This item cannot be crafted"},
	                                                  {Refusal::Mirrored, "Mirrored items cannot be changed"},
	                                                  {Refusal::Locked, "Unlock this inventory row to use this"}};
	for (const auto& [refusal, want] : refusals) {
		Check(TargetText({refusal}, false, words, word) == L('1', want), want);
	}
	const auto refused = [&](const Facts& facts, const std::vector<Row>& of) { return MakePlan(of, facts, words).refusal; };
	for (const int quality : {1, 2, 3, 5, 7, 8, 9}) {
		f = helm, f.quality = quality;
		Check(refused(f, hitpowerHelm) == Refusal::Quality, "quality " + std::to_string(quality));
		Check(refused(f, {}) == Refusal::Never, "quality " + std::to_string(quality) + " of a type no row takes");
	}
	Check(refused(helm, {}) == Refusal::Never, "a type no row takes");
	f = helm, f.circlet = true;
	Check(refused(f, hitpowerHelm) == Refusal::Never, "a circlet, the Cube's rule");
	f.mirrored = true;
	Check(refused(f, hitpowerHelm) == Refusal::Mirrored, "a mirrored item, before the rest");
	auto odd = hitpowerHelm;
	odd[0].out = odd[1].out = Rare;
	Check(refused(helm, odd) == Refusal::Never, "a row that makes something else");
	odd = hitpowerHelm, odd[1].mods[1].max = 5;
	Check(refused(helm, odd) == Refusal::Never, "a roll upside down that is no skill");

	// The Cube cuts each half on its own
	const Row half {.playerPercent = 50, .itemPercent = 50};
	Check(NewLevel(half, 91, 81) == 85 && NewLevel(half, 1, 1) == 1 && NewLevel(half, 99, 99) == 98, "half and half");
	Check(NewLevel({.level = 30, .playerPercent = 50}, 90, 80) == 30 && NewLevel({.playerPercent = 200}, 90, 80) == 99, "a fixed level, and the highest");
	Check(bonus::SkillLayer(mod("gethit-skill", 5, 4, 44)) == 44 * 64 + 4 && words.properties[ids.at("gethit-skill")].stat == 201, "the skill's stat and layer");
	return g_fail == 0 ? 0 : 1;
}
