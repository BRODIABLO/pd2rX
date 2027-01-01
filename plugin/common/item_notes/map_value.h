// core-ui: map notes (BRODIABLO/Diablo#1538): the two experience lines of a map item. The calculation, its assumptions
// and its error are in docs/features/map-notes.md.
#pragma once

#include "map_rolls.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace pd2rx::item_notes::maps {

// What the tables do not hold, per map: a plain clear's monsters and the length of its clear path. The champions, uniques
// and uniques' minions are part of the monsters.
struct ClearData {
	double monsters = 0, pathTiles = 0, champions = 0, uniques = 0, minions = 0;
};
using ClearTable = std::map<std::string, ClearData, std::less<>>;

// What the game gives a boss monster against a normal one of its class: experience and levels. Read in the captured game
// image, 0x495390 (docs/features/map-notes.md): a champion, and a unique, a superunique or one of their minions.
inline constexpr int ChampionXp = 3, ChampionLevels = 2, UniqueXp = 5, UniqueLevels = 3;

// The share of a plain clear's experience that comes from champion and unique packs, where a map has no clear data: the
// mean of five recorded clears (docs/features/map-notes.md)
inline constexpr double PackShare = 0.56;

// The same share of this map: by its clear data, without a level penalty
inline auto PackShareOf(const ClearTable& clears, std::string_view code) -> double {
	const auto it = clears.find(code);
	if (it == clears.end()) {
		return PackShare;
	}
	const ClearData& clear = it->second;
	const double uniques = clear.uniques + clear.minions, normal = clear.monsters - clear.champions - uniques;
	const double packs = clear.champions * ChampionXp + uniques * UniqueXp;
	return normal + packs > 0 ? packs / (normal + packs) : PackShare;
}

// The part of a map's rolls that every monster of a clear shares: added monsters and fortify
inline auto MixFactor(const MapTables& tables, const Map& map, const Rolls& r) -> double {
	double events = 0, xp = 0;
	for (const Monster& m : map.pool) {
		events += m.rarity;
		xp += m.rarity * m.group * m.exp;
	}
	// an added monster joins the pool with rarity 1: it changes the mix, not the number of spawns
	double added = events, addedXp = xp;
	for (const int s : AddMonsterStats) {
		if (const int row = r.values[static_cast<size_t>(s)]; row > 0 && static_cast<size_t>(row) < tables.byRow.size()) {
			const Monster& m = tables.byRow[static_cast<size_t>(row)];
			added += 1;
			addedXp += m.group * m.exp;
		}
	}
	const double mix = events > 0 && xp > 0 ? (addedXp / added) / (xp / events) : 1.0;
	// fortify scales monsters and packs by v%, and every monster but a boss gives its experience twice
	const double fortify = r[MapStat::Fortify] > 0 ? 2.0 * r[MapStat::Fortify] / 100.0 : 1.0;
	return mix * fortify;
}

// Density makes more normal packs, rarity more champion and unique packs
inline auto Density(const Rolls& r) -> double { return 1.0 + r[MapStat::Density] / 100.0; }
inline auto Rarity(const Rolls& r) -> double { return 1.0 + r[MapStat::Rarity] / 100.0; }

// What a full clear gives against a clear of the same map without its rolls, before the character's own modifiers and
// without the area level's effect on the level penalty
inline auto RollFactor(const MapTables& tables, const Map& map, double packShare, const Rolls& r) -> double {
	return MixFactor(tables, map, r) * ((1.0 - packShare) * Density(r) + packShare * Rarity(r));
}

inline auto MonsterXp(const MapTables& tables, int level) -> double {
	const auto it = tables.monsterXp.find(level);
	return it != tables.monsterXp.end() ? static_cast<double>(it->second) : 0.0;
}

// A roll that changes the experience of a clear
inline auto HasExperienceRoll(const Rolls& r) -> bool {
	bool added = false;
	for (const int s : AddMonsterStats) {
		added = added || r.values[static_cast<size_t>(s)] > 0;
	}
	return added || r[MapStat::Density] != 0 || r[MapStat::Rarity] != 0 || r[MapStat::AddXp] != 0 ||
	       r[MapStat::AreaLevel] != 0 || r[MapStat::Fortify] != 0;
}

// The first line's value: uncorrupted maps that are not unique, with a roll that affects experience
inline auto RollsValue(const MapTables& tables, const ClearTable& clears, std::string_view code, const Rolls& r)
    -> std::optional<double> {
	const auto it = tables.maps.find(code);
	if (it == tables.maps.end() || it->second.kind == Kind::Unique || r[MapStat::Corrupted] > 0 || !HasExperienceRoll(r)) {
		return std::nullopt;
	}
	const Map& map = it->second;
	const double base = MonsterXp(tables, map.areaLevel);
	const double level = base > 0 ? MonsterXp(tables, map.areaLevel + r[MapStat::AreaLevel]) / base : 1.0;
	return RollFactor(tables, map, PackShareOf(clears, code), r) * level * (1.0 + r[MapStat::AddXp] / 100.0);
}

// The character's share of a monster's experience: the level difference from level 25, then experience.txt's ExpRatio
inline auto LevelPenalty(const MapTables& tables, int character, int monster) -> double {
	double share = 1.0;
	if (character >= 25) {
		const int above = character - monster;
		if (above < 0) {
			share = static_cast<double>(character) / monster;
		} else if (above > 5) {
			constexpr int Percent[] = {81, 62, 43, 24};  // 6 to 9 levels above; 5 from 10 on
			share = (above <= 9 ? Percent[above - 6] : 5) / 100.0;
		}
	}
	const auto ratio = tables.expRatio.find(character);
	return share * (ratio != tables.expRatio.end() ? ratio->second / 1024.0 : 1.0);
}

struct Viewer {
	int level = 0;
	int ownXp = 0;  // +% experience from everything but a map
};

// Experience per path tile of one clear for the viewer; 0 where the data is missing
inline auto PerTile(const MapTables& tables, const Map& map, const ClearData& clear, const Rolls& r, const Viewer& v) -> double {
	double events = 0, xp = 0;
	for (const Monster& m : map.pool) {
		events += m.rarity * m.group;
		xp += m.rarity * m.group * m.exp;
	}
	if (events <= 0 || clear.pathTiles <= 0) {
		return 0;
	}
	const int level = map.areaLevel + r[MapStat::AreaLevel];
	// the monsters of each kind, as normal monsters without a penalty
	const double uniques = clear.uniques + clear.minions, normal = clear.monsters - clear.champions - uniques;
	const double packs = clear.champions * ChampionXp * LevelPenalty(tables, v.level, level + ChampionLevels) +
	                     uniques * UniqueXp * LevelPenalty(tables, v.level, level + UniqueLevels);
	const double monsters = normal * LevelPenalty(tables, v.level, level) * Density(r) + packs * Rarity(r);
	return monsters * (xp / events / 100.0) * MonsterXp(tables, level) * MixFactor(tables, map, r) *
	       (100.0 + v.ownXp + r[MapStat::AddXp]) / 100.0 / clear.pathTiles;
}

// The second line's value: against the average plain T1-T3 map, for characters of level 80 to 98. Nothing while the
// clear data lacks this map or any T1-T3 map.
inline auto LevelValue(const MapTables& tables, const ClearTable& clears, std::string_view code, const Rolls& r,
                       const Viewer& v) -> std::optional<double> {
	const auto it = tables.maps.find(code);
	const auto own = clears.find(code);
	if (it == tables.maps.end() || own == clears.end() || v.level < 80 || v.level > 98) {
		return std::nullopt;
	}
	double sum = 0;
	int count = 0;
	for (const auto& [other, map] : tables.maps) {
		if (!IsTierMap(map.kind)) {
			continue;
		}
		const auto clear = clears.find(other);
		if (clear == clears.end()) {
			return std::nullopt;
		}
		sum += PerTile(tables, map, clear->second, Rolls {}, v);
		++count;
	}
	const double mine = PerTile(tables, it->second, own->second, r, v);
	if (count == 0 || sum <= 0 || mine <= 0) {
		return std::nullopt;
	}
	return mine / (sum / count);
}

// "1.72x Experience" and "~2.6x at Level 98": the second is an estimate from a model of the map
inline auto RollsLine(double value) -> std::string {
	char out[32];
	std::snprintf(out, sizeof(out), "%.2fx Experience", value);
	return out;
}
inline auto LevelLine(double value, int level) -> std::string {
	char out[32];
	std::snprintf(out, sizeof(out), "~%.1fx at Level %d", value, level);
	return out;
}

}  // namespace pd2rx::item_notes::maps
