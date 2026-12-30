// core-ui: item notes: the cubemain rows the notes follow - craft rows (output `crf`), the general magic and rare rerolls (first
// input `any`), the op 30 rows that refuse those, the base upgrades and the corruption outcomes. The item is matched against a row by the game's own cube
// check (the reader's `match`), so these only name the rows and what they say.
#pragma once

#include "../shard_odds.h"
#include "../upgrade_note.h"
#include "tables.h"

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::item_notes {

namespace upgrade = pd2rx::upgrade_note;

struct Row {
	size_t index = 0;  // cubemain data row, the engine's record index
	int numInputs = 0;
	int lvl = 0, plvl = 0, ilvl = 0;  // the output's level columns
};

struct Craft {
	Row row;
	std::string family;      // "Blood", "Caster": the row's description
	std::string ingredients;  // the coloured rune and gem, "Ort + <glyph>"; empty when the row lists neither
};

struct Reroll {
	Row row;
	int quality = 0;
	std::vector<Row> blocks;  // the op 30 rows ahead of it with its ingredients: it is refused where one takes the item
};

struct Upgrade {
	Row row;
	upgrade::Tier from = upgrade::Tier::None, to = upgrade::Tier::None;
};

// A corruption + sockets row: its first input's type and quality (0: any), and the most sockets it gives
struct SocketRow {
	std::string type;
	int quality = 0;
	int most = 0;
};

// A rune and gem row that adds sockets to an item without any
struct SocketRecipe {
	Row row;
	std::string ingredients;  // "Ral + Amn + <glyph>", coloured
};

// A two-input corruption row with the Worldstone Shard, as shard_odds.h reads one
struct ShardRow {
	Row row;
	pd2rx::shard::Row odds;
};

struct Recipes {
	std::vector<Craft> crafts;
	std::vector<SocketRecipe> sockets;
	std::vector<ShardRow> shards;  // in cubemain order
	std::vector<Reroll> rerolls;
	std::vector<Upgrade> upgrades;
	// Corruption: the properties each outcome code puts on an item, and the + sockets rows
	std::map<int, std::set<std::string, std::less<>>> outcomes;
	std::vector<SocketRow> corruptSockets;
};

// Whether the reader says the item is that row's first input. `numInputs` guards a row the engine does not have as read.
struct Matcher {
	bool (*test)(const Row& row, void* user) = nullptr;
	void* user = nullptr;
	auto operator()(const Row& row) const -> bool { return test != nullptr && test(row, user); }
};

inline auto QualityOf(std::string_view token) -> int {
	// low, normal and superior are qualities too: their items take the non-magic notes, and a row of theirs takes no other
	return token == "low" ? 1 : token == "nor" ? 2 : token == "hiq" ? 3 : token == "mag" ? Magic : token == "rar" ? Rare : token == "set" ? Set : token == "uni" ? Unique
	       : token == "crf" ? Crafted : 0;
}

inline constexpr std::string_view ShardCode = "wss";

// An ingredient as the Cube lines colour it: the rune orange, the gem's glyph in its own colour
struct Ingredient {
	std::string text;
	bool rune = false, gem = false;
};

inline auto IngredientOf(const Tables& tables, std::string_view code) -> Ingredient {
	const auto name = tables.names.find(code);
	char colour = upgrade::WhiteCode;
	const std::string label = upgrade::Label(name != tables.names.end() ? std::string_view(name->second) : code, &colour);
	return {std::string(lines::Lead) + colour + label, colour == upgrade::OrangeCode,
	        label == upgrade::GemGlyph || label == upgrade::SkullGlyph};
}

inline auto Plus(const std::vector<std::string>& parts) -> std::string {
	const std::string white = std::string(lines::Lead) + upgrade::WhiteCode;
	std::string out;
	for (const std::string& part : parts) {
		out += (out.empty() ? "" : white + " + ") + part;
	}
	return out + white;
}

// "1 Magic Amulet + ... -> Caster Amulet" or "magic mask + ... -> eth caster helm": the words before the base's. The rows
// write both "hitpower" and "Hit Power"; the notes say "Hit Power"
inline auto CraftFamily(std::string_view description) -> std::string {
	const size_t arrow = description.rfind("->");
	std::string_view what = arrow == std::string_view::npos ? description : description.substr(arrow + 2);
	while (!what.empty() && (what.front() == ' ' || what.front() == '"')) {
		what.remove_prefix(1);
	}
	while (!what.empty() && (what.back() == ' ' || what.back() == '"')) {
		what.remove_suffix(1);
	}
	if (what.substr(0, 4) == "eth ") {
		what.remove_prefix(4);
	}
	const size_t last = what.rfind(' ');
	std::string family(last == std::string_view::npos ? what : what.substr(0, last));
	bool start = true;
	for (char& c : family) {
		if (start && c >= 'a' && c <= 'z') {
			c = static_cast<char>(c - 32);
		}
		start = c == ' ';
	}
	return family == "Hitpower" ? "Hit Power" : family;
}

inline auto ParseRecipes(std::string_view cubemain, const Tables& tables) -> Recipes {
	Recipes out;
	const lines::Table cube = lines::ParseTable(cubemain);
	const int description = cube.Column("description"), enabled = cube.Column("enabled"), numInputs = cube.Column("numinputs"),
	          op = cube.Column("op"), value = cube.Column("value"), output = cube.Column("output"), lvl = cube.Column("lvl"), plvl = cube.Column("plvl"), ilvl = cube.Column("ilvl");
	int inputs[7], mods[5], mins[5], maxes[5], params[5];
	for (int i = 0; i < 7; ++i) {
		inputs[i] = cube.Column("input " + std::to_string(i + 1));
	}
	for (int i = 0; i < 5; ++i) {
		const std::string mod = "mod " + std::to_string(i + 1);
		mods[i] = cube.Column(mod);
		mins[i] = cube.Column(mod + " min");
		maxes[i] = cube.Column(mod + " max");
		params[i] = cube.Column(mod + " param");
	}
	// core-events' cube op 30 (cube_ops.cpp): a row whose inputs all match ends the transmute with nothing made
	struct Block {
		Row row;
		std::vector<std::vector<std::string_view>> ingredients;  // inputs 2 to 7
	};
	std::vector<Block> blocks;
	for (size_t r = 0; r < cube.rows.size(); ++r) {
		const auto& row = cube.rows[r];
		const auto cell = [&](int column) { return lines::Table::Cell(row, column); };
		if (lines::Number(cell(enabled)) != 1) {
			continue;
		}
		const auto out1 = Tokens(cell(output));
		const auto in1 = Tokens(cell(inputs[0]));
		if (out1.empty() || in1.empty()) {
			continue;
		}
		const Row at {r, lines::Number(cell(numInputs)), lines::Number(cell(lvl)), lines::Number(cell(plvl)),
		              lines::Number(cell(ilvl))};
		std::vector<std::vector<std::string_view>> ingredients;
		for (int i = 1; i < 7; ++i) {
			ingredients.push_back(Tokens(cell(inputs[i])));
		}
		// the Worldstone Shard's rows: the roll (op 18), its outcomes (op 16) and the refusals (op 30)
		const int operation = lines::Number(cell(op));
		if (at.numInputs == 2 && !ingredients.empty() && !ingredients[0].empty() && ingredients[0].front() == ShardCode &&
		    (operation == pd2rx::shard::OpRoll || operation == pd2rx::shard::OpOutcome || operation == pd2rx::shard::OpRefuse)) {
			pd2rx::shard::Row odds {.op = operation, .value = lines::Number(cell(value))};
			if (operation == pd2rx::shard::OpRoll) {
				odds.rollMin = lines::Number(cell(mins[0]));
				odds.rollMax = lines::Number(cell(maxes[0]));
			} else if (operation == pd2rx::shard::OpOutcome) {
				if (out1.front() == "useitem") {
					odds.kind = pd2rx::shard::Kind::Bonus;
					for (int i = 0; i < 5; ++i) {
						odds.kind = cell(mods[i]) == "sock" ? pd2rx::shard::Kind::Sockets : odds.kind;
					}
				} else {
					int made = 0;
					for (const auto t : out1) {
						made = QualityOf(t) != 0 ? QualityOf(t) : made;
					}
					odds.kind = pd2rx::shard::KindOfQuality(made);
				}
			}
			out.shards.push_back({at, odds});
		}
		if (operation == 30) {
			blocks.push_back({at, std::move(ingredients)});
			continue;
		}
		// a corruption outcome: a `corrupt` mod names its code, the other mods are what it puts on
		int code = 0;
		for (int i = 0; i < 5; ++i) {
			if (cell(mods[i]) == "corrupt") {
				code = lines::Number(cell(mins[i]));
			}
		}
		if (code != 0) {
			for (int i = 0; i < 5; ++i) {
				const std::string_view prop = cell(mods[i]);
				if (prop.empty() || prop == "corrupt" || prop == "corruptnum") {
					continue;
				}
				out.outcomes[code].emplace(prop);
				if (prop == "sock") {
					SocketRow sock {std::string(in1.front())};
					for (const auto t : in1) {
						sock.quality = QualityOf(t) != 0 ? QualityOf(t) : sock.quality;
					}
					sock.most = std::max({lines::Number(cell(params[i])), lines::Number(cell(mins[i])), lines::Number(cell(maxes[i]))});
					out.corruptSockets.push_back(std::move(sock));
				}
			}
			continue;
		}
		bool sockets = false;
		for (int i = 0; i < 5; ++i) {
			sockets = sockets || cell(mods[i]) == "sock";
		}
		if (sockets && out1.front() == "useitem") {
			std::vector<std::string> parts;
			bool rune = false, gem = false, other = false;
			for (const auto& input : ingredients) {
				if (input.empty()) {
					continue;
				}
				const Ingredient i = IngredientOf(tables, input.front());
				rune = rune || i.rune;
				gem = gem || i.gem;
				other = other || (!i.rune && !i.gem);
				parts.push_back(i.text);
			}
			if (rune && gem && !other) {
				out.sockets.push_back({at, Plus(parts)});
				continue;
			}
		}
		bool craft = false;
		int quality = 0;
		upgrade::Tier to = upgrade::Tier::None, from = upgrade::Tier::None;
		for (const auto t : out1) {
			craft = craft || t == "crf";
			quality = QualityOf(t) != 0 ? QualityOf(t) : quality;
			to = upgrade::TierOf(t) != upgrade::Tier::None ? upgrade::TierOf(t) : to;
		}
		for (const auto t : in1) {
			from = upgrade::TierOf(t) != upgrade::Tier::None ? upgrade::TierOf(t) : from;
		}
		if (out1.front() == "usetype" && craft) {
			Craft c {at, CraftFamily(cell(description)), {}};
			std::string rune, gem;
			for (int i = 1; i < 7; ++i) {
				const auto t = Tokens(cell(inputs[i]));
				if (t.empty()) {
					continue;
				}
				const Ingredient ingredient = IngredientOf(tables, t.front());
				if (ingredient.rune) {
					rune = ingredient.text;
				} else if (ingredient.gem) {
					gem = ingredient.text;
				}
			}
			if (!rune.empty() && !gem.empty()) {
				c.ingredients = Plus({rune, gem});
			}
			out.crafts.push_back(std::move(c));
		} else if (out1.front() == "usetype" && (quality == Magic || quality == Rare) && in1.front() == "any") {
			Reroll reroll {at, quality, {}};
			for (const Block& block : blocks) {
				if (block.ingredients == ingredients) {
					reroll.blocks.push_back(block.row);
				}
			}
			out.rerolls.push_back(std::move(reroll));
		} else if (out1.front() == "useitem" && to != upgrade::Tier::None && from != upgrade::Tier::None &&
		           static_cast<int>(to) == static_cast<int>(from) + 1) {
			out.upgrades.push_back({at, from, to});
		}
	}
	return out;
}

}  // namespace pd2rx::item_notes
