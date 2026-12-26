// core-ui: map notes (BRODIABLO/Diablo#1538): the damage types of each map's bosses, as recorded in
// docs/features/map-notes.md from pd2rX's monstats, skills and missiles. Recheck it when a boss, its skills or
// plugin/core-events/maps/native_area.h's boss swaps change.
#pragma once

#include "../corruption_lines.h"

#include <string>
#include <string_view>

namespace pd2rx::item_notes::maps {

enum Damage : unsigned { Physical = 1, Fire = 2, Cold = 4, Lightning = 8, Poison = 16, Magic = 32 };

struct BossDamage {
	std::string_view code;
	unsigned types;
};
// m14 has no boss, and m37's boss is drawn at random during the map: neither has a line
inline constexpr BossDamage BossDamages[] = {
    {"m01", Physical | Magic},
    {"m02", Physical | Fire | Cold},
    {"m03", Physical | Cold},
    {"m04", Physical | Poison},
    {"m05", Physical | Cold},
    {"m06", Physical | Fire},
    {"m07", Physical | Fire | Poison},
    {"m08", Physical | Magic},
    {"m09", Physical | Fire | Magic},
    {"m10", Physical | Fire | Lightning},
    {"m11", Physical},
    {"m12", Physical | Cold | Lightning},
    {"m13", Physical | Poison},
    {"m15", Physical | Fire | Lightning},
    {"m16", Physical | Fire},
    {"m17", Physical | Lightning},
    {"m18", Cold},
    {"m19", Physical},
    {"m20", Physical | Magic},
    {"m21", Fire},
    {"m22", Physical | Magic},
    {"m23", Physical | Fire | Poison},
    {"m24", Physical | Poison},
    {"m25", Physical | Fire},
    {"m26", Physical | Poison},
    {"m27", Physical},
    {"m28", Physical | Lightning},
    {"m29", Physical | Fire},
    {"m30", Physical | Fire | Cold | Magic},
    {"m31", Physical | Fire | Cold | Lightning},
    {"m32", Physical | Cold | Lightning},
    {"m33", Physical | Fire | Lightning | Magic},
    {"m34", Physical | Fire | Lightning | Poison},
    {"m35", Physical | Cold | Lightning | Poison | Magic},
    {"m36", Physical | Fire | Cold | Lightning | Poison},
    {"m38", Physical | Fire | Lightning},
    {"m39", Physical | Lightning | Poison | Magic},
    {"m40", Physical | Fire},
};

// Each type in the colour the map's Immunities line gives it (the MapTier<code> strings in item-modifiers.json)
inline constexpr char DamageCodes[] = {'7', '1', '3', '9', '2', ';'};

// "Boss damage: Fire / Cold", with Physical only when it is the only type; empty for a map without a line
inline auto BossLine(std::string_view code) -> std::string {
	constexpr std::string_view Names[] = {"Physical", "Fire", "Cold", "Lightning", "Poison", "Magic"};
	std::string out;
	for (const BossDamage& boss : BossDamages) {
		if (boss.code != code) {
			continue;
		}
		const unsigned types = boss.types == Physical ? boss.types : boss.types & ~unsigned {Physical};
		for (unsigned i = 0; i < 6; ++i) {
			if (types & (1u << i)) {
				const std::string lead(pd2::corruption_lines::Lead);
				out += out.empty() ? "Boss damage: " : lead + "0 / ";
				out += lead + DamageCodes[i];
				out += Names[i];
			}
		}
	}
	return out;
}

}  // namespace pd2rx::item_notes::maps
