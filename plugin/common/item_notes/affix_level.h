// core-ui: item notes: the affix level (alvl) of an item, and the item level a craft or reroll would give it.
#pragma once

#include <algorithm>

namespace pd2rx::item_notes {

inline constexpr int MaxLevel = 99;

// The game's affix level from the item level and the base's level and magic level
inline auto AffixLevel(int itemLevel, int baseLevel, int magicLevel) -> int {
	const int level = std::max(std::min(itemLevel, MaxLevel), baseLevel);
	const int affix = magicLevel > 0 ? level + magicLevel
	                  : level < MaxLevel - baseLevel / 2 ? level - baseLevel / 2
	                                                     : 2 * level - MaxLevel;
	return std::clamp(affix, 1, MaxLevel);
}

// A cube output's item level: its lvl column plus plvl percent of the character's level plus ilvl percent of the input's
inline auto OutputItemLevel(int lvl, int plvl, int ilvl, int characterLevel, int itemLevel) -> int {
	return std::clamp(lvl + plvl * characterLevel / 100 + ilvl * itemLevel / 100, 1, MaxLevel);
}

}  // namespace pd2rx::item_notes
