// core-ui: map notes (BRODIABLO/Diablo#1538): a map item's rolls by meaning, and what the map notes read of the maps
// from pd2rX's own tables. No engine or Windows types (host check plugin/tests/map_notes_check.cpp).
#pragma once

#include "../corruption_lines.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pd2rx::item_notes::maps {

namespace lines = pd2::corruption_lines;

// One value per meaning, as the item stores it (a player penalty is negative; an add-monster stat is a monstats row)
enum class MapStat : int {
	Crush, Deadly, MaxLife, MonsterIas, MonsterFcr, PhysDamage, PlayerIas, PlayerFcr, DamageResist,
	MaxFireRes, MaxLightRes, MaxColdRes, MaxPoisonRes,
	ExtraLight, ExtraCold, ExtraFire, ExtraPoison, ExtraMagic,
	Dolls, Succubus, Vampires, Cows, Horde, Ghosts, Souls, Fetishes, Minions,
	ExtraBoss, Pierce, Density, Rarity, AddXp, AreaLevel, Fortify, Corrupted, Treacherous,
	LifeDrain, FireRes, ColdRes, LightRes, PoisonRes, PlayerDefense, HitRecovery, MonsterAttackRating,
	Count
};
inline constexpr int MapStats = static_cast<int>(MapStat::Count);
inline constexpr int AddMonsterStats[] = {
    static_cast<int>(MapStat::Dolls),  static_cast<int>(MapStat::Succubus), static_cast<int>(MapStat::Vampires),
    static_cast<int>(MapStat::Cows),   static_cast<int>(MapStat::Horde),    static_cast<int>(MapStat::Ghosts),
    static_cast<int>(MapStat::Souls),  static_cast<int>(MapStat::Fetishes), static_cast<int>(MapStat::Minions)};

// itemstatcost.txt `Stat` names, in MapStat order
inline constexpr std::string_view MapStatNames[MapStats] = {
    "map_mon_crushingblow",          "map_mon_deadlystrike",          "map_mon_maxhp_percent",
    "map_mon_fasterattackrate",      "map_mon_fastercastrate",        "map_mon_ed%",
    "map_play_fasterattackrate",     "map_play_fastercastrate",       "map_play_damageresist",
    "map_play_maxfireresist",        "map_play_maxlightresist",       "map_play_maxcoldresist",
    "map_play_maxpoisonresist",      "map_mon_phys_as_extra_ltng",    "map_mon_phys_as_extra_cold",
    "map_mon_phys_as_extra_fire",    "map_mon_phys_as_extra_pois",    "map_mon_phys_as_extra_mag",
    "map_glob_add_mon_doll",         "map_glob_add_mon_succ",         "map_glob_add_mon_vamp",
    "map_glob_add_mon_cow",          "map_glob_add_mon_horde",        "map_glob_add_mon_ghost",
    "map_glob_add_mon_souls",        "map_glob_add_mon_fetish",       "map_glob_add_mon_shriek",
    "map_glob_extra_boss",           "map_mon_pierce",                "map_glob_density",
    "map_glob_monsterrarity",        "map_play_addexperience",        "map_glob_arealevel",
    "map_glob_skirmish_mode",        "corrupted",                     "treacherous",
    "map_play_hpregen",              "map_play_fireresist",           "map_play_coldresist",
    "map_play_lightresist",          "map_play_poisonresist",         "map_play_ac%",
    "map_play_fastergethitrate",     "map_mon_tohit"};

// #1800: the wider rows new maps roll; each means what its old stat means, with the same description strings
inline constexpr std::pair<std::string_view, MapStat> WideStatNames[] = {{"map_play_ias_wide", MapStat::PlayerIas},
                                                                        {"map_play_fcr_wide", MapStat::PlayerFcr},
                                                                        {"map_play_ac%_wide", MapStat::PlayerDefense}};

struct Rolls {
	std::array<int, MapStats> values {};
	auto operator[](MapStat stat) const -> int { return values[static_cast<size_t>(stat)]; }
	auto operator[](MapStat stat) -> int& { return values[static_cast<size_t>(stat)]; }
};

// Stat id -> MapStat index, from itemstatcost.txt (D2R numbers stats by row)
inline auto ParseMapStatIds(std::string_view itemstatcost) -> std::map<int, int> {
	std::map<int, int> out;
	const lines::Table t = lines::ParseTable(itemstatcost);
	const int name = t.Column("Stat");
	for (size_t id = 0; id < t.rows.size(); ++id) {
		const std::string_view stat = lines::Table::Cell(t.rows[id], name);
		for (int i = 0; i < MapStats; ++i) {
			if (stat == MapStatNames[i]) {
				out[static_cast<int>(id)] = i;
			}
		}
		for (const auto& [wide, meaning] : WideStatNames) {
			if (stat == wide) {
				out[static_cast<int>(id)] = static_cast<int>(meaning);
			}
		}
	}
	return out;
}

inline void AddRoll(const std::map<int, int>& ids, Rolls& rolls, int stat, int value) {
	if (const auto it = ids.find(stat); it != ids.end()) {
		rolls.values[static_cast<size_t>(it->second)] += value;
	}
}

// misc.txt `type`: t1m-t3m, t4m (dungeon), t5m (unique)
enum class Kind { NotAMap, Tier1, Tier2, Tier3, Dungeon, Unique };

inline auto KindOf(std::string_view type) -> Kind {
	return type == "t1m"   ? Kind::Tier1
	       : type == "t2m" ? Kind::Tier2
	       : type == "t3m" ? Kind::Tier3
	       : type == "t4m" ? Kind::Dungeon
	       : type == "t5m" ? Kind::Unique
	                       : Kind::NotAMap;
}
inline auto IsTierMap(Kind kind) -> bool { return kind == Kind::Tier1 || kind == Kind::Tier2 || kind == Kind::Tier3; }

struct Monster {
	int exp = 0, rarity = 0;
	double group = 1;  // mean of MinGrp and MaxGrp; 1 for a fallen1 or scarab1, whose columns the populator ignores
	double party = 0, minionExp = 0;  // each member's own minions: mean of PartyMin and PartyMax, and their Exp(H)

	// the monsters of one pack, and their experience
	auto Members() const -> double { return group * (1 + party); }
	auto PackExp() const -> double { return group * (exp + party * minionExp); }
};

struct Map {
	Kind kind = Kind::NotAMap;
	int areaLevel = 0;            // levels.txt MonLvlEx(H) of misc `len`
	std::vector<Monster> pool;    // that level's nmon1-25
};

struct MapTables {
	std::map<std::string, Map, std::less<>> maps;  // by item code
	std::vector<Monster> byRow;                     // monstats rows, the Expansion divider not counted
	std::map<int, int64_t> monsterXp;               // monlvl.txt L-XP(H) by level
	std::map<int, int> monsterToHit;                // monlvl.txt L-TH(H) by level
	std::map<int, int> expRatio;                    // experience.txt ExpRatio by character level, out of 1024
};

inline auto ParseMapTables(std::string_view misc, std::string_view levels, std::string_view monstats,
                           std::string_view monlvl, std::string_view experience) -> MapTables {
	MapTables out;
	const auto number = [](const std::vector<std::string_view>& row, int column) {
		return lines::Number(lines::Table::Cell(row, column));
	};
	std::map<std::string_view, Monster> byId;
	{
		const lines::Table t = lines::ParseTable(monstats);
		const int id = t.Column("Id"), exp = t.Column("Exp(H)"), rarity = t.Column("Rarity"), min = t.Column("MinGrp"),
		          max = t.Column("MaxGrp"), base = t.Column("BaseId"), partyMin = t.Column("PartyMin"),
		          partyMax = t.Column("PartyMax"), minion1 = t.Column("minion1"), minion2 = t.Column("minion2");
		std::map<std::string_view, int> expById;  // a minion's row may come after its leader's
		for (const auto& row : t.rows) {
			expById.emplace(lines::Table::Cell(row, id), number(row, exp));
		}
		for (const auto& row : t.rows) {
			if (lines::Table::Cell(row, id) == "Expansion") {
				continue;
			}
			Monster m {number(row, exp), number(row, rarity), (number(row, min) + number(row, max)) / 2.0};
			const auto leader = lines::Table::Cell(row, base);
			m.group = m.group > 0 && leader != "fallen1" && leader != "scarab1" ? m.group : 1;
			// the game makes a party only with a minion1, and takes turns with minion2 where there is one
			if (const auto first = expById.find(lines::Table::Cell(row, minion1)); first != expById.end()) {
				const auto second = expById.find(lines::Table::Cell(row, minion2));
				m.party = (number(row, partyMin) + number(row, partyMax)) / 2.0;
				m.minionExp = second != expById.end() ? (first->second + second->second) / 2.0 : first->second;
			}
			out.byRow.push_back(m);
			byId.emplace(lines::Table::Cell(row, id), m);
		}
	}
	std::map<int, Map> byLevel;
	{
		const lines::Table t = lines::ParseTable(levels);
		const int id = t.Column("Id"), level = t.Column("MonLvlEx(H)");
		std::array<int, 25> nmon {};
		for (int i = 0; i < 25; ++i) {
			nmon[static_cast<size_t>(i)] = t.Column("nmon" + std::to_string(i + 1));
		}
		for (const auto& row : t.rows) {
			Map map {Kind::NotAMap, number(row, level), {}};
			for (const int column : nmon) {
				if (const auto it = byId.find(lines::Table::Cell(row, column)); it != byId.end()) {
					map.pool.push_back(it->second);
				}
			}
			byLevel.emplace(number(row, id), std::move(map));
		}
	}
	{
		const lines::Table t = lines::ParseTable(misc);
		const int code = t.Column("code"), type = t.Column("type"), len = t.Column("len");
		for (const auto& row : t.rows) {
			const Kind kind = KindOf(lines::Table::Cell(row, type));
			if (const auto it = byLevel.find(number(row, len)); kind != Kind::NotAMap && it != byLevel.end()) {
				Map map = it->second;
				map.kind = kind;
				out.maps.emplace(std::string(lines::Table::Cell(row, code)), std::move(map));
			}
		}
	}
	{
		const lines::Table t = lines::ParseTable(monlvl);
		const int level = t.Column("Level"), xp = t.Column("L-XP(H)"), toHit = t.Column("L-TH(H)");
		for (const auto& row : t.rows) {
			out.monsterXp.emplace(number(row, level), number(row, xp));
			out.monsterToHit.emplace(number(row, level), number(row, toHit));
		}
	}
	{
		const lines::Table t = lines::ParseTable(experience);
		const int level = t.Column("Level"), ratio = t.Column("ExpRatio");
		for (const auto& row : t.rows) {
			const std::string_view cell = lines::Table::Cell(row, level);
			if (!cell.empty() && cell.front() >= '0' && cell.front() <= '9') {  // not the MaxLvl row
				out.expRatio.emplace(lines::Number(cell), number(row, ratio));
			}
		}
	}
	return out;
}

}  // namespace pd2rx::item_notes::maps
