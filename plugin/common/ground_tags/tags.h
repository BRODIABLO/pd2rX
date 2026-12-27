// core-ui: ground tags (BRODIABLO/Diablo#1539): the [GRAIL] marker, the $ sell tag and the ($) vendor tag. Rules and
// text only, no engine or Windows types (tests/ground_tags_check.cpp). The gold, level and affix level limits are
// Erazure's, used with permission (NOTICE.md).
#pragma once

#include "../corruption_lines.h"
#include "../item_notes/facts.h"
#include "../upgrade_note.h"

#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::ground_tags {

namespace notes = pd2rx::item_notes;
namespace lines = pd2::corruption_lines;

enum Difficulty : int { Normal = 0, Nightmare = 1, Hell = 2 };
enum class Sell { None, Thousands, Gray, Orange };

inline constexpr char GrayCode = '5', PurpleCode = ';', SellCode = 'U';  // U is turquoise: no item quality uses it
inline constexpr char WhiteCode = pd2rx::upgrade_note::WhiteCode, OrangeCode = pd2rx::upgrade_note::OrangeCode;

// A label's palette index and the character of its colour code
constexpr auto CodeOf(uint32_t palette) -> char { return static_cast<char>('0' + palette); }
constexpr auto PaletteOf(char code) -> uint32_t { return static_cast<uint32_t>(code - '0'); }

inline auto Coloured(char code, std::string_view text) -> std::string {
	return std::string(lines::Lead) + code + std::string(text);
}

// ---- sell value ----

// An item's price that could not be asked for yet
inline constexpr int NoPrice = -1;

// Whether the game's price function may be called. It stops the game without a player or his quest record, and reads the
// vendor's limit by difficulty unchecked.
constexpr auto CanPrice(bool player, bool questRecord, int difficulty) -> bool {
	return player && questRecord && difficulty >= Normal && difficulty <= Hell;
}

// The tag of an item a vendor pays `price` for; None below the limit, or while the level is not known
constexpr auto SellTag(int difficulty, int level, int price) -> Sell {
	if (level < 1) {
		return Sell::None;
	}
	if (difficulty == Hell) {
		return price >= 25000 ? Sell::Orange : Sell::None;
	}
	if (difficulty == Normal && level < 30) {
		const int from = level < 5 ? 1000 : level < 10 ? 3000 : level < 20 ? 5000 : 10000;
		return price >= from ? Sell::Thousands : Sell::None;
	}
	return price >= 20000 ? Sell::Orange : level < 60 && price >= 10000 ? Sell::Gray : Sell::None;
}

// Whether an item can have the sell tag: identified, not corrupted and no runeword; magic and rare gear, jewellery, charms
// and quivers; of the non-magic items weapons, pelts and shrunken heads. Runes, gems, maps, keys and quest items never.
inline auto Sellable(const notes::Facts& f) -> bool {
	if (!f.identified || f.corruption != 0 || f.runeword || f.code == "leg") {
		return false;
	}
	if (f.quality == notes::Magic || f.quality == notes::Rare) {
		constexpr std::string_view types[] = {"weap", "armo", "ring", "amul", "jewl", "char", "misl"};
		return std::any_of(std::begin(types), std::end(types), [&](std::string_view type) { return f.Is(type); });
	}
	return f.quality >= notes::LowQuality && f.quality <= notes::Superior && (f.Is("weap") || f.Is("pelt") || f.Is("head"));
}

inline auto DollarInBrackets(char dollar) -> std::string {
	return Coloured(GrayCode, "(") + Coloured(dollar, "$") + Coloured(GrayCode, ")");
}

inline auto SellText(Sell tag, int price) -> std::string {
	switch (tag) {
		case Sell::Thousands: return Coloured(OrangeCode, "$") + Coloured(WhiteCode, std::to_string(price / 1000) + "k");
		case Sell::Gray: return DollarInBrackets(GrayCode);
		case Sell::Orange: return DollarInBrackets(OrangeCode);
		case Sell::None: break;
	}
	return {};
}

// The sell colour replaces white, magic blue, rare yellow and the gray of socketed and ethereal items. Any other colour was
// given by something that ranks the item higher. The game draws item names with palette entries of their own (white 13,
// rare 15, magic 18, set 19, unique 20, gray 25 for ethereal and 27 for socketed items), not with those of the classic
// codes 0, 9, 3, 2, 4 and 5.
constexpr auto Recolours(uint32_t palette) -> bool {
	return palette == 13 || palette == 15 || palette == 18 || palette == 25 || palette == 27 ||
	       palette == PaletteOf('0') || palette == PaletteOf('3') || palette == PaletteOf('5') || palette == PaletteOf('9');
}

// ---- Holy Grail ----

// The records of UniqueItems (or SetItems) the Grail counts, by base code
struct GrailBases {
	std::map<std::string, std::vector<int>, std::less<>> keys;
};

// `codeColumn` is the table's base column. `key(record)` gives the Grail's key of a record a base may stand for, or -1.
template <class Key>
inline auto ParseGrailBases(std::string_view table, const char* codeColumn, Key key) -> GrailBases {
	GrailBases out;
	const lines::Table t = lines::ParseTable(table);
	const int index = t.Column("index"), code = t.Column(codeColumn);
	int record = 0;
	for (const auto& row : t.rows) {
		const std::string_view name = lines::Table::Cell(row, index);
		if (name.empty() || name == "Expansion") {
			continue;  // no record of its own
		}
		if (const int k = key(record++); k >= 0) {
			auto& keys = out.keys[std::string(lines::Table::Cell(row, code))];
			if (std::find(keys.begin(), keys.end(), k) == keys.end()) {
				keys.push_back(k);
			}
		}
	}
	return out;
}

// A stat's id by its itemstatcost name, -1 without it
inline auto StatId(std::string_view itemstatcost, std::string_view stat) -> int {
	const lines::Table t = lines::ParseTable(itemstatcost);
	const int name = t.Column("Stat"), id = t.Column("*ID");
	for (const auto& row : t.rows) {
		if (lines::Table::Cell(row, name) == stat) {
			return id < 0 ? -1 : lines::Number(lines::Table::Cell(row, id));
		}
	}
	return -1;
}

// Whether the marker shows. `ownKey` is the identified item's key (-1: the Grail does not count it) and is not asked for an
// unidentified one, which is judged by its base alone, so the marker says nothing the base does not.
template <class Found>
inline auto GrailMissing(const GrailBases& bases, std::string_view code, bool identified, int ownKey, Found found) -> bool {
	if (identified) {
		return ownKey >= 0 && !found(ownKey);
	}
	const auto base = bases.keys.find(code);
	return base != bases.keys.end() && std::any_of(base->second.begin(), base->second.end(), [&](int k) { return !found(k); });
}

// ---- the label ----

// What is known of one item on the ground. A new tag is one field here and one line in Label().
struct Tags {
	Sell sell = Sell::None;
	int price = 0;
	bool grail = false;
};

struct LabelEdit {
	std::string prefix, suffix;
	uint32_t palette = 0;
};

// All extra text of a ground label: tags before the name, tags after it, and the name's colour
inline auto Label(const Tags& tags, uint32_t palette) -> LabelEdit {
	LabelEdit out {.palette = palette};
	if (tags.sell != Sell::None) {
		out.palette = Recolours(palette) ? PaletteOf(SellCode) : palette;
		out.prefix += SellText(tags.sell, tags.price) + " ";
	}
	const std::string name = Coloured(CodeOf(out.palette), "");
	if (tags.grail) {
		out.suffix += " " + Coloured(PurpleCode, "[GRAIL]");
	}
	if (!out.prefix.empty()) {
		out.prefix += name;
	}
	if (!out.suffix.empty()) {
		out.suffix += name;  // what the game appends keeps the name's colour
	}
	return out;
}

// The label with the tags before its name. A label's bottom line comes first, so the name's line is the last: an identified
// rare item has its base below its name.
inline auto WithPrefix(std::string_view text, const std::string& prefix) -> std::string {
	const size_t line = text.rfind('\n');
	const size_t name = line == std::string_view::npos ? 0 : line + 1;
	return std::string(text.substr(0, name)) + prefix + std::string(text.substr(name));
}

// ---- vendor deals ----

// Body armour and shields; no shrunken heads, and no armour that returns damage to attackers
inline auto IsArmourDeal(const notes::Facts& f, bool returnsDamage) -> bool {
	return (f.Is("tors") && !returnsDamage) || (f.Is("shld") && !f.Is("head"));
}

inline auto IsCasterDeal(const notes::Facts& f) -> bool {
	constexpr std::string_view types[] = {"barb", "drui", "necr", "sorc", "staf", "wand", "scep"};
	constexpr std::string_view codes[] = {"btl", "9tw", "7tw", "axf", "9xf", "7xf", "clb", "9cl", "spc", "9sp"};
	return std::any_of(std::begin(types), std::end(types), [&](std::string_view type) { return f.Is(type); }) ||
	       std::find(std::begin(codes), std::end(codes), f.code) != std::end(codes);
}

// A magic item in a shop worth crafting. `crafted` is the affix level a craft gives it, 0 when no craft takes it.
inline auto IsVendorDeal(const notes::Facts& f, bool returnsDamage, int difficulty, int level, int price, int crafted) -> bool {
	if (f.quality != notes::Magic || !f.identified || price <= 0) {
		return false;
	}
	if (level >= 80 && price < 70000 && crafted >= 75 && IsArmourDeal(f, returnsDamage)) {
		return true;
	}
	constexpr std::array<int, 3> under = {30000, 50000, 100000};
	return level >= 50 && difficulty >= Normal && difficulty <= Hell && price < under[static_cast<size_t>(difficulty)] &&
	       crafted >= 50 && IsCasterDeal(f);
}

// The tooltip text with the vendor tag before the item's name, or empty when the name is not in it. The game stores a
// tooltip bottom line first, so the name's line is the last that has it.
inline auto TagVendorName(std::string_view body, std::string_view name) -> std::string {
	const size_t at = name.empty() ? std::string_view::npos : body.rfind(name);
	if (at == std::string_view::npos) {
		return {};
	}
	const char code = lines::LastCode(body.substr(0, at), lines::BlueCode);
	return std::string(body.substr(0, at)) + DollarInBrackets(OrangeCode) + " " + Coloured(code, "") + std::string(body.substr(at));
}

}  // namespace pd2rx::ground_tags
