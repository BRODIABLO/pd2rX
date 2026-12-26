// core-ui: map notes (BRODIABLO/Diablo#1538): which of a map's rolls stand out in red or purple. The limits are the
// numbers of Erazure-Main.filter's map warnings (FiltersBy-Erazure/PD2-Loot-Filter at dd84bfbde, used with permission),
// matched by effect; the code is ours. The table with pd2rX's ranges is docs/features/map-notes.md.
// Limits that depend on the hovering character (life drain, resistances, defense, hit recovery, attack rating, block,
// monster defense) are not here.
#pragma once

#include "map_rolls.h"

#include <algorithm>
#include <array>
#include <string_view>

namespace pd2rx::item_notes::maps {

enum class Colour { None, Red, Purple };
using Colours = std::array<Colour, MapStats>;  // by MapStat: the colour of that roll's line

// Map lists by item code
inline constexpr std::string_view NativeSouls[] = {"m10", "m20"};
inline constexpr std::string_view NativeSuccubus[] = {"m18", "m16", "m27", "m33", "m36", "m29"};
inline constexpr std::string_view NativeMinions[] = {"m36"};
inline constexpr std::string_view ExtraBossRed[] = {"m09", "m17", "m07", "m03", "m05", "m06",
                                                    "m21", "m02", "m16", "m15", "m19", "m22"};
inline constexpr std::string_view PiercingMonsters[] = {"m13", "m20", "m06", "m16", "m24", "m01", "m21",
                                                        "m25", "m17", "m02", "m05", "m10", "m22", "m14",
                                                        "m07", "m11", "m33", "m36", "m38", "m39"};

template <size_t N>
inline auto Listed(const std::string_view (&list)[N], std::string_view code) -> bool {
	return std::find(list, list + N, code) != list + N;
}

inline auto DangerColours(std::string_view code, Kind kind, const Rolls& r) -> Colours {
	Colours out {};
	if (kind == Kind::NotAMap) {
		return out;
	}
	const bool tier = IsTierMap(kind), dungeon = kind == Kind::Dungeon, unique = kind == Kind::Unique;
	const bool corrupted = r[MapStat::Corrupted] > 0, treacherous = r[MapStat::Treacherous] > 0;
	const auto set = [&](MapStat s, Colour c) { out[static_cast<size_t>(s)] = c; };
	// `purple` 0: red only
	const auto grade = [&](MapStat s, int value, int red, int purple) {
		if (purple > 0 && value >= purple) {
			set(s, Colour::Purple);
		} else if (value >= red) {
			set(s, Colour::Red);
		}
	};
	grade(MapStat::Crush, r[MapStat::Crush], 15, 25);
	grade(MapStat::Deadly, r[MapStat::Deadly], 4, 10);
	const int life = r[MapStat::MaxLife];
	if (!treacherous && ((life >= 25 && (tier || unique)) || (life >= 15 && tier && !corrupted))) {
		set(MapStat::MaxLife, Colour::Red);
	}
	if (r[MapStat::MonsterIas] >= 20 && r[MapStat::MonsterFcr] > 0) {
		set(MapStat::MonsterIas, Colour::Red);
		set(MapStat::MonsterFcr, Colour::Red);
	}
	if (const int ed = r[MapStat::PhysDamage]; ed >= 15 || (ed >= 10 && tier && !corrupted)) {
		set(MapStat::PhysDamage, Colour::Red);
	}
	if (!treacherous && r[MapStat::PlayerIas] < 0 && r[MapStat::PlayerFcr] < 0) {
		grade(MapStat::PlayerIas, -r[MapStat::PlayerFcr], 1, 20);
		grade(MapStat::PlayerFcr, -r[MapStat::PlayerFcr], 1, 20);
	}
	grade(MapStat::DamageResist, -r[MapStat::DamageResist], 5, 15);
	if (!treacherous && r[MapStat::MaxFireRes] <= -3 && r[MapStat::MaxLightRes] < 0 && r[MapStat::MaxColdRes] < 0 &&
	    r[MapStat::MaxPoisonRes] < 0) {
		for (const MapStat s : {MapStat::MaxFireRes, MapStat::MaxLightRes, MapStat::MaxColdRes, MapStat::MaxPoisonRes}) {
			set(s, Colour::Red);
		}
	}
	// extra elemental damage: the number of kinds
	constexpr MapStat Extra[] = {MapStat::ExtraLight, MapStat::ExtraCold, MapStat::ExtraFire, MapStat::ExtraPoison,
	                             MapStat::ExtraMagic};
	int kinds = 0;
	for (const MapStat s : Extra) {
		kinds += r[s] > 0;
	}
	// a corrupted map's pair counts only without poison and magic; no pair on unique maps
	const bool weakPair = corrupted && (r[MapStat::ExtraPoison] > 0 || r[MapStat::ExtraMagic] > 0);
	const Colour extra = kinds >= 4                                                      ? Colour::Purple
	                     : kinds == 3 && !treacherous                                    ? Colour::Red
	                     : kinds == 2 && !treacherous && (tier || dungeon) && !weakPair ? Colour::Red
	                                                                                     : Colour::None;
	for (const MapStat s : Extra) {
		if (r[s] > 0) {
			set(s, extra);
		}
	}
	// added monsters; dungeons get no line
	if (tier || unique) {
		const auto added = [&](MapStat s, bool native) {
			if (r[s] > 0) {
				set(s, native ? Colour::Red : Colour::Purple);
			}
		};
		added(MapStat::Dolls, false);
		added(MapStat::Souls, Listed(NativeSouls, code));
		added(MapStat::Succubus, Listed(NativeSuccubus, code));
		added(MapStat::Minions, Listed(NativeMinions, code));
		added(MapStat::Horde, true);
	}
	if (tier && !corrupted && !treacherous && r[MapStat::ExtraBoss] > 0 && Listed(ExtraBossRed, code)) {
		set(MapStat::ExtraBoss, Colour::Red);
	}
	if (!treacherous && r[MapStat::Pierce] >= 30 && Listed(PiercingMonsters, code)) {
		set(MapStat::Pierce, Colour::Red);
	}
	return out;
}

}  // namespace pd2rx::item_notes::maps
