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

	const Settings wire = FromWire(ToWire({false, 70, 101}));
	CHECK(!wire.on && wire.healing == 70 && wire.rejuvenation == 100);
	CHECK(FromWire({1, 255, 0}).healing == 100);  // a guest's bytes are not trusted
	CHECK(!Changed({3, 80, 2}, {3, 20, 2}) && Changed({3, 80, 2}, {3, -1, 2}) && Changed({3, 80, 2}, {3, 80, 1}) &&
	      Changed({3, 80, 2}, {1, 80, 2}));

	GuestTable table;
	for (uint64_t peer = 1; peer <= 16; ++peer) {
		CHECK(table.Seen(table.Add(peer), 100 + peer));
	}
	CHECK(table.Find(0) == nullptr && table.Find(17) == nullptr && table.Find(1) != nullptr);
	table.Missed(*table.Find(9));  // a full table gives up the guest who is away, not one who plays
	table.Add(17);
	CHECK(table.Find(9) == nullptr && table.Find(1) != nullptr && table.Find(17) != nullptr);
	CHECK(table.Seen(*table.Find(17), 101));
	CHECK(!table.Seen(*table.Find(1), 101) && table.Find(1) == nullptr && table.Find(17) != nullptr);  // guest 1 came back as 17
	for (int i = 1; i < GuestTable::GoneAfter; ++i) {
		table.Missed(*table.Find(2));
	}
	CHECK(table.Find(2) != nullptr && table.Seen(*table.Find(2), 102));  // back in time
	for (int i = 0; i < GuestTable::GoneAfter; ++i) {
		table.Missed(*table.Find(2));
	}
	CHECK(table.Find(2) == nullptr);
	for (uint64_t peer = 20; peer < 120; ++peer) {  // joins without end keep a playing guest
		Guest& guest = table.Add(peer);
		table.Missed(guest);
	}
	CHECK(table.Find(3) != nullptr && table.Find(17) != nullptr);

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
	// PD2's limit of 2000 life for one potion (BRODIABLO/Diablo#2185)
	CHECK(RejuvenationLife(*Find(Code("rvl")), 100 * 256, 3000 * 256) == 1950 * 256);
	CHECK(RejuvenationLife(*Find(Code("rvl")), 100 * 256, 5000 * 256) == 2000 * 256);
	CHECK(RejuvenationLife(*Find(Code("rvl")), 4000 * 256, 5000 * 256) == 1000 * 256);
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

	{  // the thanks: the Rogue's own line, else one of four, never the same twice in a row, and all of them in sounds.txt
		int last = -1;
		CHECK(std::string(ThanksLine(RogueHireling, 3, last)) == FemaleThanks && last == -1);
		for (uint32_t roll = 0; roll < 40; ++roll) {
			const int before = last;
			const std::string said = ThanksLine(338, roll / 5, last);
			CHECK(said == MaleThanks[last]);
			CHECK(last != before);
		}
		std::ifstream sounds(PD2RX_EXCEL_DIR "/sounds.txt", std::ios::binary);
		size_t found = 0;
		while (std::getline(sounds, line)) {
			const std::string name = line.substr(0, line.find('\t'));
			found += name == FemaleThanks;
			for (const char* thanks : MaleThanks) found += name == thanks;
		}
		CHECK(found == 1 + std::size(MaleThanks));
	}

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
