// core-ui: pd2rX upgrade note (BRODIABLO/Diablo#1385). A unique, set, rare or crafted item that a cubemain
// upgrade row (output `useitem,mod,exc` or `useitem,mod,eli`) takes shows that row's recipe above the gold tooltip
// separator, in two lines:
//   Upgrade: (Req: Lvl:62)                        gold; the level the upgraded item will require: the higher of the
//                                                 item's requirement now and the new base's levelreq plus its
//                                                 item_levelreq stat (core-ui)
//   This Item, Ko, Pul, <glyph>                   runes orange, the gem glyph of its own tooltip in its colour
// The tables are read as text at load; the plugin matches the item against each row's first input in the engine's own
// cubemain record (cube_input_match.h), so item type equivalence and quality are the cube's. No engine or Windows types
// (tests/upgrade_note_check.cpp).
//
// shortcut: ingredient names come from itemtypes.txt and misc.txt (English), not the string tables; upgrade if a
// non-English player reports it.
#pragma once

#include "corruption_lines.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pd2rx::upgrade_note {

namespace lines = pd2::corruption_lines;

inline constexpr char GoldCode = '4', OrangeCode = '8', WhiteCode = '0';

enum class Tier { None, Normal, Exceptional, Elite };

struct Base {
	std::string normal, exceptional, elite;  // normcode, ubercode, ultracode
	int levelreq = 0;
	int reqstr = 0, reqdex = 0;
	std::string namestr, name;  // the name's string key and the table's name
};

// Quivers are misc.txt items with no tier columns: core-rules links these tiers in the engine's item records after each
// table load (cube_rules.cpp LinkQuiverTiers, same list), so the cube upgrades them.
inline constexpr std::string_view QuiverTiers[2][3] = {{"aqv", "aqv2", "aqv3"}, {"cqv", "cqv2", "cqv3"}};

struct Recipe {
	size_t row = 0;       // cubemain data row, the engine's record index
	int numInputs = 0;    // checked against the engine record
	Tier from = Tier::None, to = Tier::None;
	std::string ingredients;  // the coloured second line, "This Item, ..." (no level)
};

struct Data {
	std::map<std::string, Base, std::less<>> bases;  // armor.txt and weapons.txt, by code
	std::vector<Recipe> recipes;                     // in cubemain order: the first match is the one the cube runs
};

// "weap,exc,uni" -> its comma-separated tokens, quotes dropped
inline auto Tokens(std::string_view cell) -> std::vector<std::string_view> {
	std::vector<std::string_view> out;
	while (!cell.empty() && cell.front() == '"') {
		cell.remove_prefix(1);
	}
	while (!cell.empty() && cell.back() == '"') {
		cell.remove_suffix(1);
	}
	for (size_t at = 0; at <= cell.size();) {
		const size_t comma = cell.find(',', at);
		const std::string_view t = cell.substr(at, comma == std::string_view::npos ? std::string_view::npos : comma - at);
		if (!t.empty()) {
			out.push_back(t);
		}
		if (comma == std::string_view::npos) {
			break;
		}
		at = comma + 1;
	}
	return out;
}

inline auto EndsWith(std::string_view s, std::string_view tail) -> bool {
	return s.size() >= tail.size() && s.substr(s.size() - tail.size()) == tail;
}

// The gem glyph its item name starts with (item-names.json, e.g. gpv "ÿc;<glyph>ÿc0 Perfect Amethyst"): U+E913 then
// U+E906, or U+E90F for a skull
inline constexpr std::string_view GemGlyph = "\xEE\xA4\x93\xEE\xA4\x86", SkullGlyph = "\xEE\xA4\x93\xEE\xA4\x8F";

// The colour a perfect gem's glyph has in its name, or 0
inline auto GemCode(std::string_view gem) -> char {
	static constexpr std::pair<std::string_view, char> Gems[] = {{"Amethyst", ';'}, {"Diamond", '0'}, {"Emerald", '2'}, {"Sapphire", '3'}, {"Saphire", '3'} /* misc.txt gpb */,
	                                                              {"Ruby", '1'},     {"Topaz", '9'},   {"Skull", '0'}};
	for (const auto& [name, code] : Gems) {
		if (gem == name) {
			return code;
		}
	}
	return 0;
}

// An ingredient's short label and colour, from its type or item name: "Ko Rune Generic" or "Ko Rune" -> Ko in
// orange, "Generic P Amethyst" or "Perfect Amethyst" -> the gem's glyph in its colour, as on the
// gem's own tooltip. Any other name is kept, in white.
inline auto Label(std::string_view name, char* code) -> std::string {
	for (const std::string_view tail : {std::string_view(" Rune Generic"), std::string_view(" Rune")}) {
		if (EndsWith(name, tail)) {
			*code = OrangeCode;
			return std::string(name.substr(0, name.size() - tail.size()));
		}
	}
	for (const std::string_view head : {std::string_view("Generic P "), std::string_view("Perfect ")}) {
		if (name.substr(0, head.size()) == head) {
			const std::string_view gem = name.substr(head.size());
			const char c = GemCode(gem);
			if (c == 0) {
				*code = WhiteCode;
				return "Perf " + std::string(gem);
			}
			*code = c;
			return std::string(gem == "Skull" ? SkullGlyph : GemGlyph);
		}
	}
	*code = WhiteCode;
	return std::string(name);
}

inline auto TierOf(std::string_view token) -> Tier {
	return token == "bas" ? Tier::Normal : token == "exc" ? Tier::Exceptional : token == "eli" ? Tier::Elite : Tier::None;
}

// Each text must outlive the call only (the result owns its strings).
inline auto Parse(std::string_view cubemain, std::string_view itemtypes, std::string_view misc, std::string_view armor,
                  std::string_view weapons) -> Data {
	Data data;
	std::map<std::string_view, std::string_view> names;  // code -> name, item types then items
	{
		const lines::Table t = lines::ParseTable(itemtypes);
		const int code = t.Column("Code"), name = t.Column("ItemType");
		for (const auto& row : t.rows) {
			names.emplace(lines::Table::Cell(row, code), lines::Table::Cell(row, name));
		}
	}
	std::map<std::string_view, Base> miscBases;  // misc.txt code -> levelreq and name, for the quiver tiers
	const std::pair<std::string_view, bool> tables[] = {{misc, false}, {armor, true}, {weapons, true}};  // true: has tier columns
	for (const auto& [text, tiered] : tables) {
		const lines::Table t = lines::ParseTable(text);
		const int code = t.Column("code"), name = t.Column("name"), norm = t.Column("normcode"), uber = t.Column("ubercode"),
		          ultra = t.Column("ultracode"), req = t.Column("levelreq"), str = t.Column("reqstr"), dex = t.Column("reqdex"),
		          namestr = t.Column("namestr");
		for (const auto& row : t.rows) {
			const std::string_view c = lines::Table::Cell(row, code);
			if (c.empty()) {
				continue;
			}
			names.emplace(c, lines::Table::Cell(row, name));
			if (tiered) {
				data.bases.emplace(std::string(c), Base {std::string(lines::Table::Cell(row, norm)), std::string(lines::Table::Cell(row, uber)),
				                                         std::string(lines::Table::Cell(row, ultra)), lines::Number(lines::Table::Cell(row, req)),
				                                         lines::Number(lines::Table::Cell(row, str)), lines::Number(lines::Table::Cell(row, dex)),
				                                         std::string(lines::Table::Cell(row, namestr)), std::string(lines::Table::Cell(row, name))});
			} else {
				miscBases.emplace(c, Base {{}, {}, {}, lines::Number(lines::Table::Cell(row, req)), 0, 0,
				                          std::string(lines::Table::Cell(row, namestr)), std::string(lines::Table::Cell(row, name))});
			}
		}
	}
	for (const auto& tier : QuiverTiers) {
		for (const std::string_view c : tier) {
			if (const auto it = miscBases.find(c); it != miscBases.end()) {
				Base base = it->second;  // no strength or dexterity: a quiver asks none
				base.normal = tier[0];
				base.exceptional = tier[1];
				base.elite = tier[2];
				data.bases.emplace(std::string(c), std::move(base));
			}
		}
	}
	const lines::Table cube = lines::ParseTable(cubemain);
	const int enabled = cube.Column("enabled"), numInputs = cube.Column("numinputs"), output = cube.Column("output");
	int inputs[7];
	for (int i = 0; i < 7; ++i) {
		inputs[i] = cube.Column("input " + std::to_string(i + 1));
	}
	for (size_t r = 0; r < cube.rows.size(); ++r) {
		const auto& row = cube.rows[r];
		const auto out = Tokens(lines::Table::Cell(row, output));
		if (lines::Number(lines::Table::Cell(row, enabled)) != 1 || out.size() < 2 || out.front() != "useitem") {
			continue;
		}
		Tier to = Tier::None;
		for (const auto t : out) {
			to = TierOf(t) != Tier::None ? TierOf(t) : to;
		}
		Tier from = Tier::None;
		for (const auto t : Tokens(lines::Table::Cell(row, inputs[0]))) {
			from = TierOf(t) != Tier::None ? TierOf(t) : from;
		}
		if (to == Tier::None || from == Tier::None || static_cast<int>(to) != static_cast<int>(from) + 1) {
			continue;
		}
		Recipe recipe {r, lines::Number(lines::Table::Cell(row, numInputs)), from, to,
		               std::string(lines::Lead) + GoldCode + "This Item"};
		for (int i = 1; i < 7; ++i) {
			const auto t = Tokens(lines::Table::Cell(row, inputs[i]));
			if (t.empty()) {
				continue;
			}
			const auto it = names.find(t.front());
			char code = WhiteCode;
			const std::string label = Label(it != names.end() ? it->second : t.front(), &code);
			recipe.ingredients.append(lines::Lead).append(1, GoldCode).append(", ").append(lines::Lead).append(1, code).append(label);
		}
		data.recipes.push_back(std::move(recipe));
	}
	return data;
}

// `code`'s tier and the base it upgrades to under `to`, or null
inline auto Target(const Data& data, std::string_view code, Tier* tier, Tier to) -> const Base* {
	const auto it = data.bases.find(code);
	if (it == data.bases.end()) {
		*tier = Tier::None;
		return nullptr;
	}
	const Base& b = it->second;
	*tier = code == b.normal ? Tier::Normal : code == b.exceptional ? Tier::Exceptional : code == b.elite ? Tier::Elite : Tier::None;
	const std::string& next = to == Tier::Exceptional ? b.exceptional : to == Tier::Elite ? b.elite : b.normal;
	if (next.empty() || next == code) {
		return nullptr;
	}
	const auto t = data.bases.find(next);
	return t != data.bases.end() ? &t->second : nullptr;
}

// The two lines after the item's text in `text` (bottom-up: the ingredients, then the header above them), ending on
// the colour active before them. A trailing newline stays last. False, `text` untouched, when it would not fit.
inline auto Add(char* text, size_t size, const Recipe& recipe, int levelreq) -> bool {
	const std::string_view all(text, strnlen(text, size));
	const bool newline = !all.empty() && all.back() == '\n';
	std::string out(all.substr(0, newline ? all.size() - 1 : all.size()));
	const char before = lines::LastCode(out, lines::BlueCode);
	if (!out.empty()) {
		out += '\n';
	}
	out.append(recipe.ingredients).append(1, '\n').append(lines::Lead).append(1, GoldCode);
	out.append("Upgrade: (Req: Lvl:").append(std::to_string(levelreq)).append(")");
	out.append(lines::Lead).append(1, before);
	if (newline) {
		out += '\n';
	}
	if (out.size() + 1 > size) {
		return false;
	}
	std::memcpy(text, out.c_str(), out.size() + 1);
	return true;
}

// The strength or dexterity an item requires on a base that asks `base`: its requirement percent, then 10 less when
// ethereal
inline auto Requirement(int base, int percent, bool ethereal) -> int {
	if (base <= 0) {
		return 0;
	}
	const int required = base + base * percent / 100 - (ethereal ? 10 : 0);
	return required > 0 ? required : 0;
}

inline constexpr std::string_view HeaderStart = "Upgrade: (Req: Lvl:";

// The complete item text with the upgrade note's strength and dexterity and its "Next: <name>" line under the header
// on screen (BRODIABLO/Diablo#1540). Empty when the text has no upgrade note. Body text is stored bottom-up: the
// ingredients line comes before the header there.
inline auto Extend(std::string_view body, int strength, int dexterity, std::string_view next) -> std::string {
	const size_t header = body.find(HeaderStart);
	if (header == std::string_view::npos) {
		return {};
	}
	const size_t close = body.find(')', header + HeaderStart.size());
	if (close == std::string_view::npos) {
		return {};
	}
	std::string required;
	if (strength > 0) {
		required += " Str:" + std::to_string(strength);
	}
	if (dexterity > 0) {
		required += " Dex:" + std::to_string(dexterity);
	}
	std::string out(body);
	out.insert(close, required);
	if (next.empty()) {
		return out;
	}
	const std::string gold = std::string(lines::Lead) + GoldCode, white = std::string(lines::Lead) + WhiteCode;
	const std::string line = gold + "Next: " + white + std::string(next);
	const size_t start = body.rfind('\n', header), top = start == std::string_view::npos ? 0 : start + 1;
	if (body.substr(0, header).find("This Item") != std::string_view::npos) {
		out.insert(top, line + "\n");
		return out;
	}
	const size_t end = out.find('\n', header);
	const char before = lines::LastCode(body.substr(0, close), lines::BlueCode);
	out.insert(end == std::string::npos ? out.size() : end, "\n" + line + std::string(lines::Lead) + before);
	return out;
}

// A packed items-record code ('wss ' = 0x20737377) as text, padding spaces dropped
inline auto CodeText(uint32_t packed) -> std::string {
	std::string s;
	for (int i = 0; i < 4; ++i) {
		const char c = static_cast<char>((packed >> (8 * i)) & 0xff);
		if (c != ' ' && c != '\0') {
			s += c;
		}
	}
	return s;
}

}  // namespace pd2rx::upgrade_note
