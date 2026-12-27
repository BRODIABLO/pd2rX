// core-ui: item notes (BRODIABLO/Diablo#1540): the levels one item's skill bonuses give the reader's skills. A total adds
// all skills, class, skill tab, single skill, granted (oskill) and element bonuses. The +4 limit is a number of
// Vylens.filter (NOTICE.md). Skills, tabs and elements are read from the mod's tables.
#pragma once

#include "tables.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::item_notes {

inline constexpr int TotalFloor = 4, TotalsShown = 3;
inline constexpr int OwnGrantCap = 3;  // the game caps a granted skill of the reader's own class

struct ClassSkill {
	int id = 0, classId = 0, tab = 0, element = 0;
	std::string key, fallback;  // the name's string key and the table's name
};

struct SkillData {
	std::vector<ClassSkill> skills;                 // every skill of a class's tree, in skills.txt order
	std::vector<std::string> tabKeys;               // by class id * 3 + tab: charstats' StrSkillTab1-3
};

// The text of a string key in the game's language; empty when there is none
struct Strings {
	std::string (*text)(const std::string& key, void* user) = nullptr;
	void* user = nullptr;
	auto operator()(const std::string& key, const std::string& fallback) const -> std::string {
		std::string out = text != nullptr && !key.empty() ? text(key, user) : std::string {};
		return out.empty() ? fallback : out;
	}
};

inline auto ParseSkillData(std::string_view skills, std::string_view skilldesc, std::string_view charstats) -> SkillData {
	SkillData out;
	std::map<std::string, std::pair<int, std::string>, std::less<>> pages;  // skilldesc -> SkillPage, str name
	{
		const lines::Table t = lines::ParseTable(skilldesc);
		const int desc = t.Column("skilldesc"), page = t.Column("SkillPage"), name = t.Column("str name");
		for (const auto& row : t.rows) {
			pages.emplace(std::string(lines::Table::Cell(row, desc)),
			              std::pair {lines::Number(lines::Table::Cell(row, page)), std::string(lines::Table::Cell(row, name))});
		}
	}
	{
		static constexpr std::string_view Classes8[] = {"ama", "sor", "nec", "pal", "bar", "dru", "ass", "war"};
		static constexpr std::string_view Elements[] = {"fire", "ltng", "mag", "cold", "pois"};  // elemtypes.txt rows 1-5
		const lines::Table t = lines::ParseTable(skills);
		const int name = t.Column("skill"), cls = t.Column("charclass"), desc = t.Column("skilldesc"), element = t.Column("EType");
		for (size_t id = 0; id < t.rows.size(); ++id) {  // D2R numbers skills by row
			const auto& row = t.rows[id];
			const auto at = std::find(std::begin(Classes8), std::end(Classes8), lines::Table::Cell(row, cls));
			const auto page = pages.find(lines::Table::Cell(row, desc));
			if (at == std::end(Classes8) || page == pages.end() || page->second.first < 1 || page->second.first > 3) {
				continue;
			}
			const auto elem = std::find(std::begin(Elements), std::end(Elements), lines::Table::Cell(row, element));
			out.skills.push_back({static_cast<int>(id), static_cast<int>(at - std::begin(Classes8)), page->second.first - 1,
			                      elem == std::end(Elements) ? 0 : static_cast<int>(elem - std::begin(Elements)) + 1,
			                      page->second.second, std::string(lines::Table::Cell(row, name))});
		}
	}
	{
		const lines::Table t = lines::ParseTable(charstats);
		const int name = t.Column("class"), first = t.Column("StrSkillTab1"), second = t.Column("StrSkillTab2"),
		          third = t.Column("StrSkillTab3");
		for (const auto& row : t.rows) {
			if (lines::Table::Cell(row, name) != "Expansion") {
				for (const int column : {first, second, third}) {
					out.tabKeys.emplace_back(lines::Table::Cell(row, column));
				}
			}
		}
	}
	return out;
}

// "+%d to Poison and Bone Skills" -> "Poison and Bone"
inline auto TabName(std::string_view text) -> std::string {
	if (const size_t to = text.find(" to "); to != std::string_view::npos) {
		text.remove_prefix(to + 4);
	}
	for (const std::string_view tail : {std::string_view(" Skills"), std::string_view(" skills")}) {
		if (text.size() > tail.size() && text.substr(text.size() - tail.size()) == tail) {
			text.remove_suffix(tail.size());
			break;
		}
	}
	return std::string(text);
}

inline auto ValueOf(const std::map<int, int>& values, int key) -> int {
	const auto it = values.find(key);
	return it != values.end() ? it->second : 0;
}

// "Total: +6 Bone Spear, +4 Attract": up to 3 entries of +4 or more, highest first; a tab whose skills all have the same
// total is named once. Empty when nothing reaches +4 or fewer than two bonuses count for the reader.
inline auto TotalLine(const SkillData& data, const Facts& facts, int classId, const Strings& strings) -> std::string {
	const Stats& s = facts.stats;
	if (classId < 0 || classId >= BlockClasses) {
		return {};
	}
	const auto own = [&](int id) {
		return std::find_if(data.skills.begin(), data.skills.end(),
		                    [&](const ClassSkill& k) { return k.id == id && k.classId == classId; }) != data.skills.end();
	};
	int bonuses = (s.allSkills > 0 ? 1 : 0) + (s.classSkills[static_cast<size_t>(classId)] > 0 ? 1 : 0);
	for (const auto& [layer, value] : s.tabSkills) {
		bonuses += layer / 8 == classId && value > 0 ? 1 : 0;
	}
	for (const auto& [id, value] : facts.singleSkills) {
		bonuses += value > 0 && own(id) ? 1 : 0;
	}
	for (const auto& [id, value] : facts.grantedSkills) {
		bonuses += value > 0 ? 1 : 0;
	}
	for (const auto& [element, value] : facts.elementSkills) {
		bonuses += value > 0 ? 1 : 0;
	}
	if (bonuses < 2) {
		return {};
	}
	struct Entry {
		int total;
		std::string name;
	};
	std::vector<Entry> entries;
	for (int tab = 0; tab < 3; ++tab) {
		std::vector<std::pair<const ClassSkill*, int>> totals;
		for (const ClassSkill& k : data.skills) {
			if (k.classId != classId || k.tab != tab) {
				continue;
			}
			const int total = s.allSkills + s.classSkills[static_cast<size_t>(classId)] + ValueOf(s.tabSkills, classId * 8 + tab) +
			                  ValueOf(facts.singleSkills, k.id) + std::min(ValueOf(facts.grantedSkills, k.id), OwnGrantCap) +
			                  (k.element != 0 ? ValueOf(facts.elementSkills, k.element) : 0);
			totals.emplace_back(&k, total);
		}
		const bool same = totals.size() > 1 && totals.front().second >= TotalFloor &&
		                  std::all_of(totals.begin(), totals.end(), [&](const auto& t) { return t.second == totals.front().second; });
		const size_t key = static_cast<size_t>(classId * 3 + tab);
		if (same && key < data.tabKeys.size()) {
			if (const std::string name = TabName(strings(data.tabKeys[key], {})); !name.empty()) {
				entries.push_back({totals.front().second, name + " skills"});
				continue;
			}
		}
		for (const auto& [k, total] : totals) {
			if (total >= TotalFloor) {
				entries.push_back({total, strings(k->key, k->fallback)});
			}
		}
	}
	// a granted skill of another class takes all skills and its element, no class or tab bonus
	for (const auto& [id, value] : facts.grantedSkills) {
		const auto k = std::find_if(data.skills.begin(), data.skills.end(), [&](const ClassSkill& c) { return c.id == id; });
		if (k == data.skills.end() || k->classId == classId) {
			continue;
		}
		const int total = value + s.allSkills + (k->element != 0 ? ValueOf(facts.elementSkills, k->element) : 0);
		if (total >= TotalFloor) {
			entries.push_back({total, strings(k->key, k->fallback)});
		}
	}
	std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.total > b.total; });
	std::string out;
	for (size_t i = 0; i < entries.size() && i < TotalsShown; ++i) {
		out += (out.empty() ? "Total: +" : ", +") + std::to_string(entries[i].total) + " " + entries[i].name;
	}
	return out;
}

}  // namespace pd2rx::item_notes
