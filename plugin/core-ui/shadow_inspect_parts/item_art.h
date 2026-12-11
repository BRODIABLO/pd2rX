// Which inventory art a Shadow's item shows on the paper doll (#661). A unique takes its own art from the unique list, a
// set item from the set list, everything else (and a unique or set item the lists do not know) the base's art by code.
// The lists key an item by its snake-cased name. The compiled UniqueItems and SetItems rows carry no name the SDK can
// read, so the name comes from the preview tooltip, which the game builds from that row. Pure: no SDK, no game.
#pragma once

#include "item_art_table.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

namespace item_art {

// "Civerb's Ward" -> "civerbs_ward": lowercase, apostrophes dropped, each other run of non-alphanumerics one '_'.
inline auto SnakeName(std::string_view name) -> std::string {
	std::string out;
	bool gap = false;
	for (const char c : name) {
		if (c == '\'') {
			continue;
		}
		const bool alnum = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
		if (!alnum) {
			gap = !out.empty();
			continue;
		}
		if (gap) {
			out.push_back('_');
			gap = false;
		}
		out.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c));
	}
	return out;
}

enum class Source : uint8_t { None, Unique, Set, Base };

struct Choice {
	Source source = Source::None;
	const char* asset = nullptr;   // "axe/hand_axe", relative to the folder; null when the code has no art
	const char* folder = nullptr;  // the base's folder under data/hd/global/ui/items: weapon, armor or misc
};

inline constexpr const char* SourceName(Source source) noexcept {
	switch (source) {
	case Source::Unique: return "unique";
	case Source::Set: return "set";
	case Source::Base: return "base";
	case Source::None: break;
	}
	return "none";
}

// The table pads a short code with spaces, as items.json's codes read in the tables; a code padded with NULs reads the same.
constexpr auto PadCode(uint32_t code) noexcept -> uint32_t {
	for (int shift = 0; shift < 32; shift += 8) {
		if (((code >> shift) & 0xff) == 0) {
			code |= 0x20U << shift;
		}
	}
	return code;
}

inline auto BaseOf(uint32_t code) noexcept -> const CodeArt* {
	code = PadCode(code);
	const auto* end = std::end(BaseArt);
	const auto* found = std::lower_bound(std::begin(BaseArt), end, code, [](const CodeArt& row, uint32_t key) { return row.code < key; });
	return found != end && found->code == code ? found : nullptr;
}

template <size_t N>
auto NamedOf(const NamedArt (&table)[N], const std::string& key) noexcept -> const NamedArt* {
	const auto* end = std::end(table);
	const auto* found = std::lower_bound(std::begin(table), end, key, [](const NamedArt& row, const std::string& want) {
		return std::string_view(row.key) < want;
	});
	return found != end && key == found->key ? found : nullptr;
}

// The name without an item-level suffix: "The Gnasher (81)" -> "The Gnasher".
inline auto WithoutLevel(std::string_view name) noexcept -> std::string_view {
	while (!name.empty() && name.back() == ' ') {
		name.remove_suffix(1);
	}
	if (name.size() < 4 || name.back() != ')') {
		return name;
	}
	size_t open = name.size() - 1;
	while (open > 0 && name[open - 1] >= '0' && name[open - 1] <= '9') {
		--open;
	}
	if (open == name.size() - 1 || open < 2 || name[open - 1] != '(' || name[open - 2] != ' ') {
		return name;
	}
	return name.substr(0, open - 2);
}

// `quality` is the native item quality (5 set, 7 unique), `name` the item's own name as the preview shows it.
inline auto Choose(uint32_t code, int32_t quality, std::string_view name) -> Choice {
	name = WithoutLevel(name);
	const CodeArt* base = BaseOf(code);
	if ((quality == 5 || quality == 7) && !name.empty()) {
		const std::string key = SnakeName(name);
		const NamedArt* named = quality == 7 ? NamedOf(UniqueArt, key) : NamedOf(SetArt, key);
		if (named != nullptr) {
			return {quality == 7 ? Source::Unique : Source::Set, named->art[std::min<uint8_t>(base != nullptr ? base->tier : 0, 2)],
			        base != nullptr ? base->folder : nullptr};
		}
	}
	return base != nullptr ? Choice{Source::Base, base->asset, base->folder} : Choice{};
}

// The sprite path setImageSprite takes: the layout form (backslashes, no extension) under the HD UI folder, where the
// item art sits in the base's table folder: "items\weapon\axe\hand_axe", "items\misc\uniquering\nagelring".
inline auto SpritePath(const Choice& choice) -> std::string {
	std::string path = std::string("items\\") + (choice.folder != nullptr ? choice.folder : "misc") + "\\";
	for (const char* p = choice.asset; *p != '\0'; ++p) {
		path.push_back(*p == '/' ? '\\' : *p);
	}
	return path;
}

}  // namespace item_art
