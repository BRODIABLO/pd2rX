// core-ui: item notes: the dexterity a character needs for maximum block with a shield.
#pragma once

namespace pd2rx::item_notes {

inline constexpr int MaxBlockPercent = 75;

// The game's chance to block is total * (dexterity - 15) / (2 * level), capped at 75; `total` is the class factor, the
// shield's block and every +to block. 0 when there is nothing to block with.
inline auto MaxBlockDexterity(int total, int level) -> int {
	if (total <= 0 || level <= 0) {
		return 0;
	}
	const int need = MaxBlockPercent * 2 * level;  // smallest d with total * (d - 15) >= need
	return 15 + (need + total - 1) / total;
}

}  // namespace pd2rx::item_notes
