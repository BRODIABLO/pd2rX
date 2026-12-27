// core-ui: pd2rX, the game's own wording for a property a cubemain row gives, with its range ("+10-15% Chance to Pierce";
// right-click crafts, BRODIABLO/Diablo#1496). What a property does comes from properties.txt and itemstatcost.txt as text at
// load, the words from the game's strings. A property this does not know has no wording, never a wrong one. No engine types,
// so plugin/tests/craft_infusion_check.cpp covers it.
#pragma once

#include "corruption_lines.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::bonus {

// One mod of a cubemain row, as the compiled record holds it
struct Mod {
	int property = -1;  // properties.txt row
	int param = 0, min = 0, max = 0;
	int chance = 0;  // 1-99: the row gives it that often. 0 and 100: always
};
constexpr auto Always(const Mod& mod) noexcept -> bool { return mod.chance <= 0 || mod.chance >= 100; }

enum class Kind : uint8_t {
	None,
	Format,  // `key` holds the value itself: "%+d to Life"
	Value,   // the value stands beside `key`, by descfunc and descval
	Skill,   // "%d%% Chance to cast level %d %s when struck": `min` is the chance, `max` the level, `param` the skill
};

struct Wording {
	Kind kind = Kind::None;
	std::string key;
	int func = 0, place = 0;  // Value: descfunc 1-4, descval 1 before and 2 after the words
	int stat = -1;            // Skill: its itemstatcost row
};

struct Table {
	std::vector<Wording> properties;  // by properties.txt row
	std::vector<std::string> skills;  // by skills.txt row: the string key of its name
};

namespace detail {

namespace lines = pd2::corruption_lines;

// A row to the game: the Expansion row is not one
inline auto IsRow(const lines::Table& table, const std::vector<std::string_view>& row) -> bool {
	return lines::Table::Cell(row, 0) != "Expansion" && !table.header.empty();
}

struct Stat {
	int id = 0, func = 0, place = 0, group = 0;
	std::string key, groupKey;
};

}  // namespace detail

inline auto Parse(std::string_view properties, std::string_view stats, std::string_view skills, std::string_view skillDesc) -> Table {
	using namespace detail;
	std::map<std::string, Stat, std::less<>> byName;
	std::map<int, int> groupSize;
	{
		const lines::Table t = lines::ParseTable(stats);
		const int name = t.Column("Stat"), func = t.Column("descfunc"), place = t.Column("descval"), key = t.Column("descstrpos"),
		          group = t.Column("dgrp"), groupFunc = t.Column("dgrpfunc"), groupKey = t.Column("dgrpstrpos");
		int id = 0;
		for (const auto& r : t.rows) {
			if (!IsRow(t, r)) {
				continue;
			}
			const auto cell = [&](int column) { return lines::Table::Cell(r, column); };
			Stat s {id++, lines::Number(cell(func)), lines::Number(cell(place)), lines::Number(cell(group)), std::string(cell(key))};
			if (lines::Number(cell(groupFunc)) == 19) {
				s.groupKey = cell(groupKey);
			}
			++groupSize[s.group];
			byName.emplace(std::string(cell(name)), std::move(s));
		}
	}
	Table out;
	{
		const lines::Table t = lines::ParseTable(properties);
		for (const auto& r : t.rows) {
			if (!IsRow(t, r)) {
				continue;
			}
			Wording& w = out.properties.emplace_back();
			std::vector<const Stat*> gives;
			int first = 0;
			bool known = true;
			for (char n = '1'; n <= '7'; ++n) {
				const int func = lines::Number(lines::Table::Cell(r, t.Column(std::string("func") + n)));
				if (func == 0) {
					continue;
				}
				const auto stat = byName.find(lines::Table::Cell(r, t.Column(std::string("stat") + n)));
				if (first == 0) {
					first = func;
				}
				if (stat != byName.end()) {
					gives.push_back(&stat->second);
				}
				// 1, 2 and 8 roll the value for a stat, 3 gives the same roll to one more
				known &= stat != byName.end() && (n == '1' ? func == 1 || func == 2 || func == 8 : func == 3 || func == 1);
			}
			if (gives.empty()) {  // the properties without a stat of their own
				const char* key = first == 5 ? "ModStr1g" : first == 6 ? "ModStr1f" : first == 7 ? "strModEnhancedDamage" : first == 23 ? "strethereal" : nullptr;
				if (key != nullptr) {
					w = {Kind::Format, key};
				}
			} else if (first == 11 && gives.size() == 1 && gives[0]->func == 15) {
				w = {.kind = Kind::Skill, .key = gives[0]->key, .stat = gives[0]->id};
			} else if (known && gives.size() == 1) {
				const Stat& s = *gives[0];
				if (s.func == 19) {
					w = {Kind::Format, s.key};
				} else if (s.func >= 1 && s.func <= 4) {
					w = {Kind::Value, s.key, s.func, s.place};
				}
			} else if (known && gives[0]->group != 0 && groupSize[gives[0]->group] == static_cast<int>(gives.size())) {
				bool same = true;  // the whole group with one value is one line
				for (const Stat* s : gives) {
					same &= s->group == gives[0]->group && !s->groupKey.empty();
				}
				if (same) {
					w = {Kind::Format, gives[0]->groupKey};
				}
			}
		}
	}
	std::map<std::string, std::string, std::less<>> names;
	{
		const lines::Table t = lines::ParseTable(skillDesc);
		const int id = t.Column("skilldesc"), name = t.Column("str name");
		for (const auto& r : t.rows) {
			names.emplace(std::string(lines::Table::Cell(r, id)), std::string(lines::Table::Cell(r, name)));
		}
	}
	{
		const lines::Table t = lines::ParseTable(skills);
		const int desc = t.Column("skilldesc");
		for (const auto& r : t.rows) {
			if (IsRow(t, r)) {
				const auto name = names.find(lines::Table::Cell(r, desc));
				out.skills.push_back(name != names.end() ? name->second : std::string {});
			}
		}
	}
	return out;
}

// "10-15", or "5" when the row does not roll
inline auto Range(int min, int max) -> std::string { return std::to_string(min) + (max != min ? "-" + std::to_string(max) : ""); }

// `text` with its printf fields filled in order: %d and %i, with or without + (every value here is 0 or more), %s and %%.
// Nothing for another field, or for a field without a value. Fewer fields than values is fine ("Knockback").
inline auto Fill(std::string_view text, const std::vector<std::string>& values) -> std::optional<std::string> {
	std::string out;
	size_t next = 0;
	for (size_t i = 0; i < text.size(); ++i) {
		if (text[i] != '%') {
			out += text[i];
			continue;
		}
		if (++i < text.size() && text[i] == '%') {
			out += '%';
			continue;
		}
		if (i < text.size() && text[i] == '+') {
			out += '+';
			++i;
		}
		if (i >= text.size() || (text[i] != 'd' && text[i] != 'i' && text[i] != 's') || next == values.size()) {
			return {};
		}
		out += values[next++];
	}
	return out;
}

// The layer of a skill event's stat: the skill and its level, as the game packs them
constexpr auto SkillLayer(const Mod& mod) noexcept -> int { return mod.param << 6 | (mod.max & 63); }

inline auto WordingOf(const Table& table, int property) -> const Wording* {
	return property >= 0 && static_cast<size_t>(property) < table.properties.size() ? &table.properties[property] : nullptr;
}

// The mod's line, or nothing. `word(key)`: the game's string, empty when there is none.
template <typename Word>
auto Line(const Table& table, const Mod& mod, Word word) -> std::optional<std::string> {
	const Wording* w = WordingOf(table, mod.property);
	if (w == nullptr || w->kind == Kind::None) {
		return {};
	}
	const std::string text = word(w->key);
	if (text.empty()) {
		return {};
	}
	if (w->kind == Kind::Skill) {
		// 0 or less is worked out from the item level by the game
		if (mod.min < 1 || mod.max < 1 || mod.param < 0 || static_cast<size_t>(mod.param) >= table.skills.size() || table.skills[mod.param].empty()) {
			return {};
		}
		const std::string skill = word(table.skills[mod.param]);
		return skill.empty() ? std::nullopt : Fill(text, {std::to_string(mod.min), std::to_string(mod.max), skill});
	}
	if (mod.min < 0 || mod.max < mod.min) {
		return {};  // a penalty has other words
	}
	const std::string range = Range(mod.min, mod.max);
	if (w->kind == Kind::Format) {
		return Fill(text, {range});
	}
	if (w->place == 0) {
		return text;
	}
	const std::string value = (w->func == 1 || w->func == 4 ? "+" : "") + range + (w->func == 2 || w->func == 4 ? "%" : "");
	return w->place == 1 ? value + " " + text : text + " " + value;
}

}  // namespace pd2rx::bonus
