// core-ui: item notes (BRODIABLO/Diablo#1536): the runewords a non-magic item with empty sockets can make, and the
// level each finished item requires. No engine or Windows types.
//
// A runeword fits as the game picks one (runes.txt rows in order, the first whose types and runes match): `complete`,
// not barred outside the ladder, an itype the base has and no etype it has, and exactly as many runes as sockets. The
// ladder columns are read as for a character outside the ladder.
//
// The level is the game's own rule (ITEMS_GetRequiredLevel, 0x376de0 on 93847): the highest of the base's levelreq, each
// rune's, the reqlevel of each skill the item grants (item_singleskill; item_nonclassskill takes 6 more for a character
// of another class), plus the item's item_levelreq.
#pragma once

#include "tables.h"

#include <algorithm>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::item_notes {

struct Grant {
	int skill = 0;
	bool classless = false;  // item_nonclassskill
};

struct Runeword {
	std::string key;       // runes.txt Name: its string key
	std::string fallback;  // its English name, for a key with no string
	std::vector<std::string> itypes, etypes, runes;
	std::vector<Grant> grants;
};

struct Rune {
	std::string label;  // "Vex"
	int levelReq = 0;
};

struct Skill {
	int level = 0;
	int classId = -1;
};

struct Runewords {
	std::vector<Runeword> words;  // enabled rows, in table order
	std::map<std::string, Rune, std::less<>> runes;  // misc.txt, by code
	std::map<int, Skill> skills;  // skills.txt, by id
};

struct Fit {
	const Runeword* word;
	int level;
};

inline auto Trimmed(std::string_view s) -> std::string {
	const size_t from = s.find_first_not_of(" \t\r\n"), to = s.find_last_not_of(" \t\r\n");
	return from == std::string_view::npos ? std::string {} : std::string(s.substr(from, to - from + 1));
}

inline auto Lower(std::string_view s) -> std::string {
	std::string out(s);
	for (char& c : out) {
		c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
	}
	return out;
}

inline auto ParseRunewords(std::string_view runes, std::string_view misc, std::string_view properties,
                           std::string_view skills) -> Runewords {
	Runewords out;
	std::map<std::string, int, std::less<>> skillIds;  // by lower-case name
	{
		static constexpr std::string_view ClassCodes[] = {"ama", "sor", "nec", "pal", "bar", "dru", "ass", "war"};
		const lines::Table t = lines::ParseTable(skills);
		const int name = t.Column("skill"), id = t.Column("*Id"), owner = t.Column("charclass"), level = t.Column("reqlevel");
		for (const auto& row : t.rows) {
			if (lines::Table::Cell(row, id).empty()) {
				continue;
			}
			Skill skill {lines::Number(lines::Table::Cell(row, level))};
			for (int c = 0; c < static_cast<int>(std::size(ClassCodes)); ++c) {
				skill.classId = lines::Table::Cell(row, owner) == ClassCodes[c] ? c : skill.classId;
			}
			const int number = lines::Number(lines::Table::Cell(row, id));
			out.skills.emplace(number, skill);
			skillIds.emplace(Lower(lines::Table::Cell(row, name)), number);
		}
	}
	std::map<std::string, bool, std::less<>> granting;  // properties.txt code -> grants a classless skill
	{
		const lines::Table t = lines::ParseTable(properties);
		const int code = t.Column("code");
		for (int i = 1; i <= 7; ++i) {
			const int stat = t.Column("stat" + std::to_string(i));
			for (const auto& row : t.rows) {
				const std::string_view s = lines::Table::Cell(row, stat);
				if (s == "item_singleskill" || s == "item_nonclassskill") {
					granting.emplace(lines::Table::Cell(row, code), s == "item_nonclassskill");
				}
			}
		}
	}
	{
		const lines::Table t = lines::ParseTable(misc);
		const int code = t.Column("code"), name = t.Column("name"), level = t.Column("levelreq");
		for (const auto& row : t.rows) {
			const std::string_view n = lines::Table::Cell(row, name);
			if (const size_t at = n.rfind(" Rune"); at != std::string_view::npos && at + 5 == n.size()) {
				out.runes.emplace(lines::Table::Cell(row, code),
				                  Rune {std::string(n.substr(0, at)), lines::Number(lines::Table::Cell(row, level))});
			}
		}
	}
	const lines::Table t = lines::ParseTable(runes);
	const int key = t.Column("Name"), english = t.Column("*Rune Name"), complete = t.Column("complete"),
	          barred = t.Column("disallowCraftingInNonLadder");
	std::map<std::string_view, std::string> names;  // key -> English name: a key's second row (other item types) has none
	for (const auto& row : t.rows) {
		if (const std::string name = Trimmed(lines::Table::Cell(row, english)); !name.empty()) {
			names.emplace(lines::Table::Cell(row, key), name);
		}
	}
	for (const auto& row : t.rows) {
		const auto cell = [&](int column) { return lines::Table::Cell(row, column); };
		if (lines::Number(cell(complete)) != 1 || lines::Number(cell(barred)) == 1) {
			continue;
		}
		const auto named = names.find(cell(key));
		Runeword word {std::string(cell(key)), named != names.end() ? named->second : Trimmed(cell(key))};
		const auto list = [&](const char* column, int count, std::vector<std::string>& into) {
			for (int i = 1; i <= count; ++i) {
				if (const std::string value = Trimmed(cell(t.Column(column + std::to_string(i)))); !value.empty()) {
					into.push_back(value);
				}
			}
		};
		list("itype", 6, word.itypes);
		list("etype", 3, word.etypes);
		list("Rune", 6, word.runes);
		for (int i = 1; i <= 7; ++i) {
			const auto property = granting.find(cell(t.Column("T1Code" + std::to_string(i))));
			if (property == granting.end()) {
				continue;
			}
			const std::string param = Trimmed(cell(t.Column("T1Param" + std::to_string(i))));
			const auto skill = skillIds.find(Lower(param));
			const bool number = !param.empty() && param.find_first_not_of("0123456789") == std::string::npos;
			if (skill != skillIds.end() || number) {
				word.grants.push_back({skill != skillIds.end() ? skill->second : lines::Number(param), property->second});
			}
		}
		if (!word.runes.empty()) {
			out.words.push_back(std::move(word));
		}
	}
	return out;
}

// The level the item requires once `word` is in it, for a character of `classId`
inline auto RunewordLevel(const Tables& tables, const Runewords& data, const Runeword& word, const Facts& facts,
                          int classId) -> int {
	const auto base = tables.bases.find(facts.code);
	int level = base != tables.bases.end() ? base->second.levelReq : 0;
	for (const std::string& code : word.runes) {
		if (const auto rune = data.runes.find(code); rune != data.runes.end()) {
			level = std::max(level, rune->second.levelReq);
		}
	}
	const auto grant = [&](int id, bool classless) {
		if (const auto skill = data.skills.find(id); skill != data.skills.end()) {
			const bool other = classless && (classId < 0 || skill->second.classId != classId);
			level = std::max(level, skill->second.level + (other ? 6 : 0));
		}
	};
	for (const Grant& g : word.grants) {
		grant(g.skill, g.classless);
	}
	for (const int id : facts.skills) {
		grant(id, false);
	}
	for (const int id : facts.classlessSkills) {
		grant(id, true);
	}
	return level + facts.stats.levelReq;
}

// Whether the item can take runes into a runeword at all
inline auto RunewordBase(const Facts& facts) -> bool {
	return facts.quality >= LowQuality && facts.quality <= Superior && facts.sockets > 0 && !facts.filled && !facts.runeword;
}

// Highest level first, then by English name
inline auto RunewordsFor(const Tables& tables, const Runewords& data, const Facts& facts, int classId) -> std::vector<Fit> {
	std::vector<Fit> out;
	if (!RunewordBase(facts)) {
		return out;
	}
	const auto isOne = [&](const std::string& type) { return facts.Is(type); };
	for (const Runeword& word : data.words) {
		if (word.runes.size() != static_cast<size_t>(facts.sockets) ||
		    std::none_of(word.itypes.begin(), word.itypes.end(), isOne) ||
		    std::any_of(word.etypes.begin(), word.etypes.end(), isOne) ||
		    std::any_of(out.begin(), out.end(), [&](const Fit& f) { return f.word->runes == word.runes; })) {
			continue;  // the last: the game makes the first row of the same runes
		}
		out.push_back({&word, RunewordLevel(tables, data, word, facts, classId)});
	}
	std::stable_sort(out.begin(), out.end(), [](const Fit& a, const Fit& b) {
		return a.level != b.level ? a.level > b.level : a.word->fallback < b.word->fallback;
	});
	return out;
}

}  // namespace pd2rx::item_notes
