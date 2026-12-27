// core-ui: pd2rX, what a craft infusion makes of an item, from the cubemain rows that take the two (right-click crafts,
// BRODIABLO/Diablo#1496). No engine types, so plugin/tests/craft_infusion_check.cpp covers it. The caller lists the
// infusion's rows whose first input takes the item, whatever quality they ask for, in file order.
#pragma once

#include "bonus_text.h"
#include "cube_refusals.h"
#include "shard_odds.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::craft {

using pd2::cuberefuse::Code;
using pd2rx::bonus::Mod;
using pd2rx::shard::Coloured;

inline constexpr uint32_t Infusions[] = {Code("crfh"), Code("crfb"), Code("crfc"), Code("crfs"), Code("crfv"), Code("crfu"), Code("crfp")};
constexpr auto IsInfusion(uint32_t code) noexcept -> bool {
	return std::any_of(std::begin(Infusions), std::end(Infusions), [code](uint32_t c) { return c == code; });
}

inline constexpr int Magic = 4, Rare = 6, Crafted = 8;  // D2's quality numbers, as cubemain's compiled rows hold them
inline constexpr int MaxMods = 5, MaxLevel = 99;

struct Row {
	int in = 0;                         // the quality the row takes, 0: any
	int out = 0;                        // the quality it makes
	int level = 0;                      // a fixed item level, 0: from the two percents
	int playerPercent = 0, itemPercent = 0;
	int count = 0;
	Mod mods[MaxMods] {};
	const void* record = nullptr;  // the compiled cubemain row
};

struct Facts {
	uint32_t material = 0;
	int quality = 0;
	bool mirrored = false, circlet = false;
	bool filled = false;  // items in its sockets, lost with it
	int itemLevel = 0, playerLevel = 0;
};

enum class Refusal : uint8_t { None, Quality, Never, Mirrored, Locked };

struct Plan {
	Refusal refusal = Refusal::Never;
	const Row* row = nullptr;
	int level = 0;  // the new item's; 0: this game cannot tell
};

// The Cube's own sum: each part is cut to a whole number, and the result is 1 to the highest level (0x526b94 in the mapped
// D2RLoader 1.4.2 image)
constexpr auto NewLevel(const Row& row, int playerLevel, int itemLevel) noexcept -> int {
	const int level = row.level != 0 ? row.level : playerLevel * row.playerPercent / 100 + itemLevel * row.itemPercent / 100;
	return std::clamp(level, 1, MaxLevel);
}

// The one kind of mod the SDK cannot give a new item: a skill's chance (min) above its level (max), as PropertySpec wants
// minimum <= maximum. The row's own native mod adds it after.
constexpr auto SdkTakes(const Mod& mod) noexcept -> bool { return mod.min <= mod.max; }

// The ethereal row's own mod: creation refuses the property and has a state for it, with the same defense and durability
inline auto IsEthereal(const Mod& mod, const bonus::Table& words) -> bool {
	const bonus::Wording* w = bonus::WordingOf(words, mod.property);
	return w != nullptr && w->key == "strethereal";
}

// Whether this part can give everything the row promises
inline auto Known(const Row& row, const bonus::Table& words) -> bool {
	return row.out == Crafted && std::all_of(row.mods, row.mods + row.count, [&](const Mod& mod) {
		const bonus::Wording* w = bonus::WordingOf(words, mod.property);
		return SdkTakes(mod) || (w != nullptr && w->kind == bonus::Kind::Skill);
	});
}

// The caller adds Locked, which needs the inventory
inline auto MakePlan(const std::vector<Row>& rows, const Facts& facts, const bonus::Table& words) -> Plan {
	const pd2::cuberefuse::Item cube[] {{.quality = facts.quality, .mirrored = facts.mirrored, .circlet = facts.circlet}, {.code = facts.material}};
	const auto refused = pd2::cuberefuse::Check(cube, 2, true);
	if (refused == pd2::cuberefuse::Refusal::Mirrored) {
		return {Refusal::Mirrored};
	}
	if (refused != pd2::cuberefuse::Refusal::None || rows.empty()) {
		return {Refusal::Never};
	}
	for (const Row& row : rows) {
		if (row.in == 0 || row.in == facts.quality) {
			return Known(row, words) ? Plan {Refusal::None, &row, NewLevel(row, facts.playerLevel, facts.itemLevel)} : Plan {Refusal::Never};
		}
	}
	return {facts.quality == Magic || facts.quality == Rare ? Refusal::Never : Refusal::Quality};
}

inline auto RefusalText(Refusal refusal) noexcept -> std::string_view {
	switch (refusal) {
	case Refusal::Quality: return "Needs a magic or rare item";
	case Refusal::Mirrored: return "Mirrored items cannot be changed";
	case Refusal::Locked: return "Unlock this inventory row to use this";
	default: return "This item cannot be crafted";
	}
}

// Top to bottom, one line each. `word(key)`: the game's string, as bonus::Line.
template <typename Word>
auto TargetText(const Plan& plan, bool filled, const bonus::Table& words, Word word) -> std::string {
	using namespace pd2rx::shard;
	if (plan.refusal != Refusal::None) {
		return Coloured(Red, RefusalText(plan.refusal));
	}
	std::string text = Coloured(Gold, "Click to craft");
	for (int m = 0; m < plan.row->count; ++m) {
		if (const Mod& mod = plan.row->mods[m]; bonus::Always(mod)) {
			text += "\n" + Coloured(White, bonus::Line(words, mod, word).value_or("Plus another bonus"));
		}
	}
	return text + "\n" + Coloured(White, "Plus random crafted bonuses") + "\n" +
	       (plan.level > 0 ? Coloured(White, "New item level: " + std::to_string(plan.level)) + "\n" : std::string()) +
	       Coloured(Red, filled ? "Current bonuses are lost, socketed items are lost" : "Current bonuses are lost");
}

// The infusion's own lines
inline auto Description() -> std::string { return Coloured('5', "Right-click, then click a magic or rare item to craft"); }
inline auto ArmedText() -> std::string {
	return Coloured(pd2rx::shard::Gold, "Now click a magic or rare item to craft") + "\n" + Coloured(pd2rx::shard::White, "Shift + click to keep using it");
}

}  // namespace pd2rx::craft
