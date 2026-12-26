// core-ui: item notes (BRODIABLO/Diablo#1536): the ethereal weapons worth corrupting into a rare, and the chance of it.
// The bases and level limits are the ones of the Brick Bases section of Erazure's loot filter, used with Erazure's
// permission (NOTICE.md); the check is our own. The chance is pd2rX's own corruption rows'.
#pragma once

#include "affix_level.h"
#include "recipes.h"

#include <algorithm>
#include <string_view>

namespace pd2rx::item_notes::brick {

inline constexpr int LeastItemLevel = 85, LeastAffixLevel = 75;

struct Pick {
	int classId;  // Amazon 0 to Assassin 6
	std::string_view code;
};

inline constexpr Pick Picks[] = {
    // Barbarian
    {4, "glv"}, {4, "9gl"}, {4, "7gl"}, {4, "mau"}, {4, "9m9"}, {4, "7m7"}, {4, "pik"}, {4, "9p9"}, {4, "7p7"}, {4, "ssp"},
    {4, "9s9"}, {4, "7s7"},
    // Paladin
    {3, "fla"}, {3, "9fl"}, {3, "7fl"}, {3, "whm"}, {3, "9wh"}, {3, "7wh"},
    // Amazon
    {0, "am5"}, {0, "ama"}, {0, "amf"},
    // Assassin
    {6, "axf"}, {6, "9xf"}, {6, "7xf"},
    // Druid
    {5, "gax"}, {5, "9ga"}, {5, "7ga"},
};

inline auto Picked(int classId, std::string_view code) -> bool {
	return std::any_of(std::begin(Picks), std::end(Picks), [&](const Pick& p) { return p.classId == classId && p.code == code; });
}

// Ethereal, normal or superior, no sockets, never corrupted, a picked base of this class at the two levels
inline auto Suits(const Tables& tables, const Facts& facts, int classId) -> bool {
	const auto base = tables.bases.find(facts.code);
	return (facts.quality == Normal || facts.quality == Superior) && facts.ethereal && !facts.runeword && !facts.filled &&
	       facts.sockets == 0 && facts.corruption == 0 && facts.corruptor == 0 && Picked(classId, facts.code) &&
	       base != tables.bases.end() && facts.itemLevel >= LeastItemLevel &&
	       AffixLevel(facts.itemLevel, base->second.level, base->second.magicLevel) >= LeastAffixLevel;
}

// The share of the rolls that make the item a rare, as the Cube runs the rows that take it; empty when none does
inline auto RareChance(const Recipes& recipes, const Facts& facts, const Matcher& match) -> std::string {
	std::vector<pd2rx::shard::Row> rows;
	for (const ShardRow& row : recipes.shards) {
		if (match(row.row)) {
			rows.push_back(row.odds);
		}
	}
	const pd2rx::shard::Plan plan = pd2rx::shard::MakePlan(rows, facts.corruption != 0 || facts.corruptor != 0, facts.mirrored);
	if (plan.refusal != pd2rx::shard::Refusal::None) {
		return {};
	}
	const pd2rx::shard::Odds odds = pd2rx::shard::Count(rows, *plan.roll);
	const int rare = odds.rolls[static_cast<int>(pd2rx::shard::Kind::Rare)];
	return rare > 0 ? pd2rx::shard::Percent(rare, odds.total) : std::string {};
}

}  // namespace pd2rx::item_notes::brick
