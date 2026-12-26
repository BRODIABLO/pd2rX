// core-ui: item notes: the affix level (alvl) of an item, and the item level a craft or reroll would give it.
#pragma once

#include <algorithm>

namespace pd2rx::item_notes {

inline constexpr int MaxLevel = 99;

// What the client reads for an item whose level the host did not send. D2R sends an item's level (at most 99) only when
// its base has ShowLevel set, else 1; D2RLoader's display_item_levels sets it on armor, weapons, rings, amulets, jewels
// and cm1-cm3 charms, not on maps. A real level 1 reads the same.
inline constexpr int UnknownLevel = 1;

// The game's affix level from the item level and the base's level and magic level
inline auto AffixLevel(int itemLevel, int baseLevel, int magicLevel) -> int {
	const int level = std::max(std::min(itemLevel, MaxLevel), baseLevel);
	const int affix = magicLevel > 0 ? level + magicLevel
	                  : level < MaxLevel - baseLevel / 2 ? level - baseLevel / 2
	                                                     : 2 * level - MaxLevel;
	return std::clamp(affix, 1, MaxLevel);
}

// A cube output's item level, as the cube executor: its lvl column alone where set, else plvl percent of the character's
// level plus ilvl percent of the input's, each rounded down on its own
inline auto OutputItemLevel(int lvl, int plvl, int ilvl, int characterLevel, int itemLevel) -> int {
	return std::clamp(lvl != 0 ? lvl : plvl * characterLevel / 100 + ilvl * itemLevel / 100, 1, MaxLevel);
}

}  // namespace pd2rx::item_notes
