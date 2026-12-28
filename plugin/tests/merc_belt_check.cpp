// Host check of Merc Belt's rules (merc-belt/policy.hpp), and of its potion values against the committed misc.txt.
#include "policy.hpp"

#include <fstream>
#include <sstream>
#include <vector>

using namespace merc_belt;

static int g_failed = 0;
#define CHECK(c) \
	do { \
		if (!(c)) { \
			std::printf("FAILED line %d: %s\n", __LINE__, #c); \
			++g_failed; \
		} \
	} while (0)

static auto Row(const std::string& line) -> std::vector<std::string> {
	std::vector<std::string> out(1);
	for (const char c : line) {
		if (c == '\t') {
			out.emplace_back();
		} else if (c != '\r') {
			out.back() += c;
		}
	}
	return out;
}

int main() {
	CHECK(RowsOf(0) == 1 && RowsOf(4) == 1 && RowsOf(8) == 2 && RowsOf(12) == 3 && RowsOf(16) == 4 && RowsOf(99) == 4);
	CHECK(RowOpen(3, 1) && !RowOpen(2, 1) && RowOpen(0, 4) && !RowOpen(0, 3));

	Settings s;
	Grid g {};
	CHECK(Drink(s, g, 10, 100, false) == -1);
	g[14] = Kind::Healing;
	g[15] = Kind::Rejuvenation;
	CHECK(Drink(s, g, 50, 100, false) == -1);  // "below": 50% is not
	CHECK(Drink(s, g, 49, 100, false) == 14);
	CHECK(Drink(s, g, 49, 100, true) == -1);   // one healing potion at a time
	CHECK(Drink(s, g, 24, 100, true) == 15);
	CHECK(Drink(s, g, 0, 100, false) == -1);   // dead
	g[15] = Kind::None;
	CHECK(Drink(s, g, 24, 100, false) == 14);  // no rejuvenation left
	s.healing = 0;
	CHECK(Drink(s, g, 1, 100, false) == -1);
	s = {.on = false};
	CHECK(Drink(s, g, 1, 100, false) == -1);

	g = {};
	CHECK(NextMove(g, 1).from == -1);
	g[1] = Kind::Healing;  // falls to the bottom
	CHECK(NextMove(g, 4).from == 1 && NextMove(g, 4).to == 13);
	g = {};
	g[8] = g[12] = Kind::Healing;  // row 2 closed, a free cell in the open row
	CHECK(NextMove(g, 2).from == -1);
	CHECK(NextMove(g, 1).from == 8 && NextMove(g, 1).to == 13);
	g[13] = g[14] = g[15] = Kind::Healing;
	CHECK(NextMove(g, 1).from == 8 && NextMove(g, 1).to == Out);

	CHECK(FreeCell(g, 1) == -1);  // the open row is full
	CHECK(FreeCell(g, 2) == 9);   // row 2 holds one potion
	CHECK(FreeCell(Grid {}, 4) == 12);
	g.fill(Kind::Healing);
	CHECK(FreeCell(g, 4) == -1);

	CHECK(RegenPerFrame(*Find(Code("hp5"))) == 640);
	CHECK(RejuvenationLife(*Find(Code("rvs")), 100, 1000) == 350);
	CHECK(RejuvenationLife(*Find(Code("rvl")), 900, 1000) == 100);
	CHECK(Find(Code("mp1")) == nullptr);

	const Settings back = Parse(Text({.on = false, .healing = 70, .rejuvenation = 5}));
	CHECK(!back.on && back.healing == 70 && back.rejuvenation == 5);
	CHECK(Parse("healing_below = 900\r\njunk").healing == 100 && Parse("").on);

	std::ifstream misc(PD2RX_EXCEL_DIR "/misc.txt", std::ios::binary);
	std::string line;
	std::getline(misc, line);
	const auto head = Row(line);
	const auto column = [&](const char* name) {
		for (size_t i = 0; i < head.size(); ++i) {
			if (head[i] == name) return i;
		}
		CHECK(!"misc.txt column");
		return size_t {0};
	};
	const size_t code = column("code"), stat = column("stat1"), calc = column("calc1"), len = column("len"), type = column("type");
	int seen = 0;
	while (std::getline(misc, line)) {
		const auto row = Row(line);
		if (row.size() <= calc || (row[type] != "hpot" && row[type] != "rpot") || row[stat].empty()) {
			continue;  // the old hpo, hpf, rps and rpl rows never spawn and do nothing
		}
		++seen;
		const Potion* p = row[code].size() == 3 ? Find(Code({row[code][0], row[code][1], row[code][2], 0})) : nullptr;
		CHECK(p != nullptr);
		if (p != nullptr) {
			CHECK(row[calc] == std::to_string(p->amount));
			CHECK(row[len] == (p->frames != 0 ? std::to_string(p->frames) : ""));
			CHECK(row[stat] == (p->kind == Kind::Healing ? "hpregen" : "hitpoints"));
		}
	}
	CHECK(seen == static_cast<int>(std::size(Potions)));

	std::ifstream armor(PD2RX_EXCEL_DIR "/armor.txt", std::ios::binary);
	std::getline(armor, line);
	const auto pieces = Row(line);
	const auto place = [&](const char* name) {
		size_t i = 0;
		while (i < pieces.size() && pieces[i] != name) ++i;
		CHECK(i < pieces.size());
		return i;
	};
	const size_t beltCode = place("code"), beltType = place("type"), beltRow = place("belt");
	size_t belts = 0;
	while (std::getline(armor, line)) {
		const auto row = Row(line);
		if (row.size() <= beltRow || row.size() <= beltType || row[beltType] != "belt") continue;
		++belts;
		CHECK(row[beltCode].size() == 3);
		CHECK(std::to_string(BeltRow(Code({row[beltCode][0], row[beltCode][1], row[beltCode][2], 0}))) == row[beltRow]);
	}
	CHECK(belts == std::size(Belts));

	std::ifstream hirelings(PD2RX_EXCEL_DIR "/hireling.txt", std::ios::binary);
	std::getline(hirelings, line);
	const auto columns = Row(line);
	size_t klass = 0;
	while (klass < columns.size() && columns[klass] != "Class") ++klass;
	std::array<bool, std::size(Hirelings)> used {};
	while (std::getline(hirelings, line)) {
		const auto row = Row(line);
		if (row.size() <= klass || row[klass].empty()) continue;
		const auto id = static_cast<uint32_t>(std::stoul(row[klass]));
		CHECK(IsHireling(id));
		for (size_t i = 0; i < used.size(); ++i) used[i] = used[i] || Hirelings[i] == id;
	}
	for (const bool u : used) CHECK(u);
	if (g_failed == 0) {
		std::printf("merc-belt policy: all checks passed\n");
	}
	return g_failed == 0 ? 0 : 1;
}
