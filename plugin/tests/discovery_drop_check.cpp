// The drop announcement's spoiler rule on the committed unique and set tables (BRODIABLO/Diablo#2052).
#include "maps/discovery_drop.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

std::vector<std::string> Cells(const std::string& line) {
	std::vector<std::string> cells(1);
	for (const char c : line) {
		if (c == '\t') cells.emplace_back();
		else if (c != '\r') cells.back() += c;
	}
	return cells;
}

struct Table {
	std::vector<std::string> names;
	std::vector<grail::BaseRow> rows;  // by compiled record: the Expansion separator is not one

	int Record(std::string_view name) const {
		for (size_t i = 0; i < names.size(); ++i)
			if (names[i] == name) return static_cast<int>(i);
		std::printf("FAIL: no row %.*s\n", static_cast<int>(name.size()), name.data());
		std::exit(1);
	}
	int Identity(int category, std::string_view name) const { return catalogue_identity::discoveryKey(category, Record(name)); }
};

Table Load(const std::filesystem::path& file, const char* code) {
	std::ifstream in(file, std::ios::binary);
	std::string line;
	std::getline(in, line);
	const auto head = Cells(line);
	size_t codeAt = head.size(), rarityAt = head.size();
	for (size_t i = head.size(); i-- > 0;) {
		if (head[i] == code) codeAt = i;
		if (head[i] == "rarity") rarityAt = i;
	}
	Table table;
	while (std::getline(in, line)) {
		const auto cells = Cells(line);
		if (cells[0] == "Expansion") continue;
		uint32_t packed = 0;
		if (codeAt < cells.size())
			for (size_t i = 0; i < 4; ++i)
				packed |= static_cast<uint32_t>(static_cast<unsigned char>(i < cells[codeAt].size() ? cells[codeAt][i] : ' ')) << (8 * i);
		table.names.push_back(cells[0]);
		table.rows.push_back({packed, rarityAt < cells.size() ? static_cast<uint32_t>(std::atoi(cells[rarityAt].c_str())) : 0u});
	}
	return table;
}

bool Announces(const Table& table, int category, std::string_view name, std::initializer_list<std::string_view> found) {
	std::set<int> known;
	for (const auto other : found) known.insert(table.Identity(category, other));
	return grail::announcesDrop(
		category, table.Record(name), [&](int record) { return table.rows.at(static_cast<size_t>(record)); },
		[&](int identity) { return known.count(identity) != 0; });
}

}  // namespace

int main(int, char** argv) {
	namespace fs = std::filesystem;
	fs::path root = fs::absolute(argv[0]).parent_path();
	const fs::path excel = fs::path("files") / "data" / "global" / "excel";
	while (!fs::exists(root / excel) && root != root.parent_path()) root = root.parent_path();
	const Table unique = Load(root / excel / "uniqueitems.txt", "code");
	const Table set = Load(root / excel / "setitems.txt", "item");
	Check(!unique.rows.empty() && !set.rows.empty(), "the committed tables load");

	Check(Announces(unique, 0, "Templar's Might", {}) && Announces(unique, 0, "Tyrael's Might", {}),
	      "with neither Sacred Armor found, either one announces");
	Check(!Announces(unique, 0, "Tyrael's Might", {"Templar's Might"}), "the last Sacred Armor is silent: Tyrael's Might");
	Check(!Announces(unique, 0, "Templar's Might", {"Tyrael's Might"}), "the last Sacred Armor is silent: Templar's Might");
	Check(!Announces(unique, 0, "Templar's Might", {"Templar's Might"}), "a found unique is silent");
	Check(Announces(unique, 0, "Mang Song's Lesson", {}), "a base with one Grail item announces");
	Check(!Announces(set, 1, "Sigon's Visor", {"Sigon's Visor"}), "a found set item is silent");
	Check(Announces(set, 1, "Sigon's Visor", {}) || Announces(set, 1, "Sigon's Gage", {}), "a missing set item announces");

	// Item rows with rarity 0 never drop: they do not make a base ambiguous.
	Check(unique.rows.at(static_cast<size_t>(unique.Record("Overlords Helm"))).rarity == 0 &&
	          unique.rows.at(static_cast<size_t>(unique.Record("Itheraels Path"))).rarity == 0,
	      "Overlord's Helm and Itherael's Path have rarity 0");

	// Every base of both tables: nothing found, everything announces; only one missing, it is silent exactly when the
	// base holds two or more Grail items that drop.
	int three = 0;
	for (int category = 0; category < 2; ++category) {
		const Table& table = category == 0 ? unique : set;
		std::set<uint32_t> done;
		for (const auto& entry : catalogue_identity::records(category)) {
			const grail::BaseRow row = table.rows.at(static_cast<size_t>(entry.record));
			if (!entry.has(catalogue_identity::Counted) || !row.rarity || !done.insert(row.code).second) continue;
			std::set<int> items;
			for (const auto& other : catalogue_identity::records(category)) {
				const grail::BaseRow r = table.rows.at(static_cast<size_t>(other.record));
				if (other.has(catalogue_identity::Counted) && r.rarity && r.code == row.code) items.insert(other.identity);
			}
			const auto rowOf = [&](int record) { return table.rows.at(static_cast<size_t>(record)); };
			const bool none = grail::announcesDrop(category, entry.record, rowOf, [](int) { return false; });
			const bool last = grail::announcesDrop(category, entry.record, rowOf,
			                                       [&](int id) { return id != entry.identity; });
			bool fine = none && last == (items.size() < 2);
			if (items.size() >= 3) {
				++three;
				// Two of them missing: still announced.
				const int second = *items.rbegin() != entry.identity ? *items.rbegin() : *items.begin();
				fine = fine && grail::announcesDrop(category, entry.record, rowOf,
				                                    [&](int id) { return id != entry.identity && id != second; });
			}
			if (!fine) Check(false, table.names[static_cast<size_t>(entry.record)].c_str());
		}
	}
	Check(three >= 2, "bases with three or more were covered");
	return g_failures ? 1 : 0;
}
