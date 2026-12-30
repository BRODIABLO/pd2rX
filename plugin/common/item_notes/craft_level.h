// core-ui: item notes (BRODIABLO/Diablo#1540): the character level a craft needs for the affix level worth having on
// this kind of item. The affix levels are numbers of Erazure-Main.filter, used with permission (NOTICE.md).
#pragma once

#include "affix_level.h"
#include "facts.h"

#include <string_view>

namespace pd2rx::item_notes {

// The affix level wanted on a craft base, 0 when the filter names none
inline auto WantedAffixLevel(const Facts& f) -> int {
	const std::string_view code = f.code;
	for (const std::string_view claw : {"btl", "9tw", "7tw", "axf", "9xf", "7xf", "wsp", "clb", "9cl", "spc", "9sp"}) {
		if (code == claw) {
			return 50;
		}
	}
	if (f.Is("circ")) {
		return 0;
	}
	if (f.Is("ring")) {
		return 76;
	}
	if (f.Is("amul")) {
		return 90;
	}
	if (f.Is("bow") || f.Is("xbow") || f.Is("taxe") || f.Is("tkni") || f.Is("ajav")) {
		return 75;
	}
	if (f.Is("staf") || f.Is("orb")) {
		return 50;
	}
	if (f.Is("wand")) {
		return code == "wnd" || code == "ywn" || code == "9wn" ? 0 : 50;
	}
	// The filter's `TMACE` is the item type mace; clubs and hammers are its other maces, so the clubs not named above
	// stand with the swords (docs/features/item-notes.md)
	if (f.Is("mace")) {
		return 75;
	}
	if (f.Is("swor") || f.Is("pole") || f.Is("spea") || f.Is("club") || f.Is("hamm") || f.Is("axe") || f.Is("jave")) {
		return 56;
	}
	if (f.Is("glov")) {
		return 59;
	}
	if (f.Is("boot")) {
		return 65;
	}
	if (f.Is("belt")) {
		return 80;
	}
	if (f.Is("helm") || f.Is("head")) {
		return 65;
	}
	return f.Is("tors") || f.Is("shld") ? 75 : 0;
}

// The lowest character level above `level` at which the craft (its output level columns) reaches `wanted`; 0 when the
// craft reaches it already or no level does
inline auto CraftLevelFor(int lvl, int plvl, int ilvl, int itemLevel, int baseLevel, int magicLevel, int level, int wanted) -> int {
	const auto at = [&](int character) {
		return AffixLevel(OutputItemLevel(lvl, plvl, ilvl, character, itemLevel), baseLevel, magicLevel);
	};
	if (wanted <= 0 || level <= 0 || at(level) >= wanted) {
		return 0;
	}
	for (int character = level + 1; character <= MaxLevel; ++character) {
		if (at(character) >= wanted) {
			return character;
		}
	}
	return 0;
}

}  // namespace pd2rx::item_notes
