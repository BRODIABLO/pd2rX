// Host check of common/shard_odds.h, on small rows and on the committed cubemain.txt.
#include "corruption_lines.h"
#include "shard_odds.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

using namespace pd2rx::shard;
namespace lines = pd2::corruption_lines;

static int g_fail = 0;
static void Check(bool ok, const std::string& name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name.c_str());
	g_fail += ok ? 0 : 1;
}

static std::filesystem::path g_exe;
static auto ReadCube() -> std::string {
	for (auto dir = g_exe.parent_path(); !dir.empty() && dir != dir.parent_path(); dir = dir.parent_path()) {
		if (const auto path = dir / "files/data/global/excel/cubemain.txt"; std::filesystem::exists(path)) {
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
		if (c == ',') out.emplace_back();
		else if (c != '"') out.back() += c;
	}
	return out;
}

struct Item {
	std::set<std::string> types;  // its item types and code, or the unique's name
	std::string quality;
	bool sockets;
	bool ethereal = false;
};

static const uint8_t g_makesEthereal = 0;  // the `record` of a row whose output says `eth`

// "t2me": an item type, not a code
static auto IsMapType(const std::string& name) -> bool { return name.size() == 4 && name[0] == 't' && name.substr(2) == "me"; }

// The rows of `shard` and `item`, in file order, as the plugin reads them off the compiled records
static auto RowsFor(const lines::Table& t, const Item& item, const char* shard, bool* known) -> std::vector<Row> {
	const auto col = [&](const std::string& name) { return t.Column(name); };
	static const std::set<std::string> qualities {"low", "nor", "hiq", "mag", "set", "rar", "uni", "crf"};
	std::vector<Row> rows;
	for (const auto& r : t.rows) {
		const auto cell = [&](const std::string& name) { return lines::Table::Cell(r, col(name)); };
		if (lines::Number(cell("enabled")) != 1 || lines::Number(cell("numinputs")) != 2 || Split(cell("input 2"))[0] != shard) continue;
		const auto in = Split(cell("input 1"));
		bool ok = item.types.count(in[0]) != 0;
		for (size_t i = 1; i < in.size(); ++i) {
			if (in[i] == "sock") ok = ok && item.sockets;
			else if (in[i] == "nos") ok = ok && !item.sockets;
			else if (in[i] == "eth") ok = ok && item.ethereal;
			else if (qualities.count(in[i]) != 0) ok = ok && in[i] == item.quality;
			else *known = false;  // a qualifier the plugin does not test
		}
		if (!ok) continue;
		Row row {.op = lines::Number(cell("op")), .value = lines::Number(cell("value"))};
		const auto out = Split(cell("output"));
		if (out[0] == "useitem") {
			row.kind = Kind::Bonus;
			for (int m = 1; m <= 5; ++m) {
				const auto mod = cell("mod " + std::to_string(m));
				if (mod == "sock") row.kind = Kind::Sockets;
				if (mod == "corruptnum" && row.op == OpRoll) {
					row.rollMin = lines::Number(cell("mod " + std::to_string(m) + " min"));
					row.rollMax = lines::Number(cell("mod " + std::to_string(m) + " max"));
				}
			}
		} else {
			const uint8_t type = out[0] == "usetype" ? 0xff : IsMapType(out[0]) ? 0xfd : 0xfc;
			row.kind = KindOfOutput(type, out[1] == "mag" ? 4 : out[1] == "set" ? 5 : out[1] == "rar" ? 6 : out[1] == "uni" ? 7 : 0);
			row.record = std::count(out.begin(), out.end(), "eth") != 0 ? &g_makesEthereal : nullptr;
		}
		rows.push_back(row);
	}
	return rows;
}

int main(int, char** argv) {
	g_exe = std::filesystem::absolute(argv[0]);
	const std::vector<Row> rows {{OpRoll, 0, 1, 1000, Kind::Bonus}, {OpOutcome, 250, 0, 0, Kind::Rare}, {OpOutcome, 500, 0, 0, Kind::Sockets},
	                             {OpOutcome, 1000, 0, 0, Kind::Bonus}};
	const Plan plan = MakePlan(rows, false);
	Check(plan.refusal == Refusal::None && plan.roll == &rows[0], "an item with every outcome is accepted");
	Check(Pick(rows, 1) == &rows[1] && Pick(rows, 250) == &rows[1] && Pick(rows, 251) == &rows[2] && Pick(rows, 1000) == &rows[3] &&
	          Pick(rows, 1001) == nullptr, "a roll at the value still takes the row");
	int counted[static_cast<int>(Kind::Count)] {};
	for (int roll = 1; roll <= 1000; ++roll) ++counted[static_cast<int>(Pick(rows, roll)->kind)];
	const Odds odds = Count(rows, rows[0]);
	Check(std::equal(std::begin(counted), std::end(counted), std::begin(odds.rolls)), "the odds shown are the rolls picked");
	const std::string g = std::string(Lead) + Gold, r = std::string(Lead) + Red, w = std::string(Lead) + White;
	Check(TargetText(plan, rows, {}) == g + "Click to corrupt\n" + r + "25% - Replaced by a random rare with sockets or a corrupted bonus\n" + w + "25% - Adds sockets\n" + w +
	                                        "50% - Adds a corrupted bonus", "tooltip lines");
	Check(TargetText(plan, rows, {.filled = true}).find("corrupted bonus, socketed items are lost") != std::string::npos, "filled sockets are named");
	Check(MakePlan(rows, true).refusal == Refusal::Corrupted && TargetText(MakePlan(rows, true), rows, {}) == r + "Already corrupted", "a corrupted item is refused");
	Check(TargetText(MakePlan(rows, false, true), rows, {}) == r + "Mirrored items cannot be corrupted", "a mirrored item is refused");
	Check(MakePlan(rows, true, true).refusal == Refusal::Mirrored, "a mirrored corrupted item is refused as mirrored");
	Check(MakePlan({}, false).refusal == Refusal::NoRecipe, "no row refuses");
	Check(MakePlan({{OpRefuse}, rows[0], rows[3]}, false).refusal == Refusal::Normal, "an op 30 row ahead refuses");
	Check(MakePlan({rows[0], rows[1]}, false).refusal == Refusal::CubeOnly, "a gap in the outcomes refuses before a shard is spent");
	Check(MakePlan({rows[0]}, false).refusal == Refusal::NoRecipe, "a roll with no outcome refuses");
	Check(MakePlan({rows[3], rows[0]}, false).refusal == Refusal::CubeOnly, "an outcome ahead of the roll refuses");
	Check(MakePlan({rows[0], {OpOutcome, 1000}}, false).refusal == Refusal::CubeOnly, "an unknown output refuses");
	Check(KindOfOutput(0xff, 6) == Kind::Rare && KindOfOutput(0xfc, 7) == Kind::Unique && KindOfOutput(0xfc, 4) == Kind::Magic &&
	          KindOfOutput(0xfd, 6) == Kind::Unsupported, "a named output is read by its type byte");
	Check(TargetText({Refusal::Stacked}, rows, {}) == r + "Split this stack to corrupt one", "a stack is refused");
	Check(Percent(250, 1000) == "25%" && Percent(30, 3000) == "1%" && Percent(1, 3000) == "0.1%" && Percent(26, 3000) == "0.9%", "percent text");

	const std::string text = ReadCube();
	const lines::Table table = lines::ParseTable(text);
	Check(table.rows.size() > 2000, "the committed cubemain.txt is read");
	bool known = true;
	struct Case { const char* name; const char* shard; Item item; int replaced, sockets; };  // expected share in rolls of 1000
	const Case cases[] {
	    {"magic helm, no sockets", "wss", {{"helm", "armo"}, "mag", false}, 250, 250},
	    {"unique helm, sockets", "wss", {{"helm", "armo"}, "uni", true}, 250, 0},
	    {"rare sword, no sockets", "wss", {{"weap"}, "rar", false}, 250, 250},
	    {"crafted sword, sockets", "wss", {{"weap"}, "crf", true}, 250, 0},
	    {"set shield, sockets", "wss", {{"shld", "armo"}, "set", true}, 250, 0},
	    {"unique bow, sockets", "wss", {{"weap", "misl", "bow"}, "uni", true}, 250, 0},
	    {"white sword, no sockets", "wss", {{"weap"}, "nor", false}, 500, 500},
	    {"unique belt", "wss", {{"belt", "armo"}, "uni", false}, -1, -1},
	    {"rare ring", "wss", {{"ring", "rin"}, "rar", false}, -1, 0},
	    {"rare amulet", "wss", {{"amul"}, "rar", false}, -1, 0},
	    {"Annihilus", "cwss", {{"Annihilus", "cm1"}, "uni", false}, 200, 0},
	};
	// An ethereal weapon or armor stays ethereal when it becomes a rare, and nothing else becomes ethereal (BRODIABLO/Diablo#2181)
	for (const Case& c : cases) {
		Item kept = c.item;
		kept.ethereal = true;
		const auto plain = RowsFor(table, c.item, c.shard, &known), ethereal = RowsFor(table, kept, c.shard, &known);
		const bool gear = c.item.types.count("weap") != 0 || c.item.types.count("armo") != 0;
		bool right = true, sameOdds = true;
		for (int roll = 1; roll <= 1000; ++roll) {
			const Row *a = Pick(plain, roll), *b = Pick(ethereal, roll);
			sameOdds = sameOdds && a != nullptr && b != nullptr && a->kind == b->kind;
			right = right && sameOdds && a->record == nullptr && (b->record == &g_makesEthereal) == (gear && b->kind == Kind::Rare);
		}
		Check(sameOdds, std::string(c.name) + ": an ethereal one has the same odds");
		Check(right, std::string(c.name) + ": only an ethereal weapon or armor becomes an ethereal rare");
	}
	for (const Case& c : cases) {
		const auto found = RowsFor(table, c.item, c.shard, &known);
		const Plan p = MakePlan(found, false);
		if (p.refusal != Refusal::None) {
			Check(false, std::string(c.name) + ": refused, " + std::string(RefusalText(p.refusal)));
			continue;
		}
		const Odds o = Count(found, *p.roll);
		int sum = 0, replaced = 0;
		for (int k = 0; k < static_cast<int>(Kind::Count); ++k) {
			sum += o.rolls[k];
			replaced += Replaces(static_cast<Kind>(k)) ? o.rolls[k] : 0;
		}
		const int sockets = o.rolls[static_cast<int>(Kind::Sockets)];
		std::printf("%s: %d replaced, %d sockets of %d\n", c.name, replaced, sockets, o.total);
		Check(sum == o.total && (c.replaced < 0 || replaced == c.replaced) && (c.sockets < 0 || sockets == c.sockets), std::string(c.name) + ": odds");
	}
	// White boots, gloves and belts take the same white armor rows as a helm, but the game never gives them a socket
	const auto white = [&](const char* type, const char* quality, bool socketless) {
		const auto found = RowsFor(table, {{type, "armo"}, quality, false}, "wss", &known);
		return TargetText(MakePlan(found, false), found, {.socketless = socketless});
	};
	const auto half = [](const char* gets) {
		return Coloured(Gold, "Click to corrupt") + "\n" + Coloured(Red, std::string("50% - Replaced by a random rare with ") + gets) + "\n";
	};
	for (const char* quality : {"low", "nor", "hiq"}) {
		for (const char* type : {"boot", "glov", "belt"}) {
			Check(white(type, quality, true) == half("a corrupted bonus") + Coloured(White, "50% - No change"), std::string(quality) + " " + type + ": no sockets to add");
		}
		for (const char* type : {"helm", "tors"}) {
			Check(white(type, quality, false) == half("sockets or a corrupted bonus") + Coloured(White, "50% - Adds sockets"), std::string(quality) + " " + type + ": adds sockets");
		}
	}
	for (const char* tier : {"t1me", "t2me", "t3me", "t4me"}) {
		const auto found = RowsFor(table, {{tier, "map"}, "rar", false}, "wss", &known);
		const Plan p = MakePlan(found, false);
		const Odds o = p.roll != nullptr ? Count(found, *p.roll) : Odds {};
		Check(p.refusal == Refusal::None && o.rolls[static_cast<int>(Kind::Unique)] == (std::string_view(tier) == "t4me" ? 0 : 30) &&
		          o.rolls[static_cast<int>(Kind::Bonus)] + o.rolls[static_cast<int>(Kind::Unique)] == 3000, std::string("rare ") + tier + " map: odds");
		Check(MakePlan(RowsFor(table, {{tier, "map"}, "nor", false}, "wss", &known), false).refusal == Refusal::Normal, std::string("white ") + tier + " map: refused");
	}
	Check(MakePlan(RowsFor(table, {{"cm1", "char"}, "mag", false}, "wss", &known), false).refusal == Refusal::NoRecipe, "a small charm is refused");
	Check(MakePlan(RowsFor(table, {{"helm", "armo"}, "uni", true}, "cwss", &known), false).refusal == Refusal::NoRecipe, "the tainted shard takes no helm");
	Check(MakePlan(RowsFor(table, {{"t5me", "map"}, "uni", false}, "wss", &known), false, false, true).refusal == Refusal::NoRecipe, "a unique map is refused");
	Check(known, "corruption rows use only qualifiers the plugin tests");
	return g_fail == 0 ? 0 : 1;
}
