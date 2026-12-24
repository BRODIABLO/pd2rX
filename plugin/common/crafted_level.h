// core-rules: the level requirement PD2 gives crafted items (#1866), without engine types, so
// plugin/tests/crafted_level_check.cpp covers it.
#pragma once

#include <algorithm>
#include <initializer_list>
#include <cstdint>

namespace pd2::craftedlevel {

// What an item's requirement is made of. PD2 and D2R combine the same terms; they differ only in the crafted bonus, on
// the item itself (`bonus`) and on a crafted filler (`fillers` differs).
struct Terms {
	int32_t affix = 0;    // the highest requirement of the item's affixes (a class requirement for that class)
	int32_t affixes = 0;  // how many affixes the item has
	int32_t base = 0;     // items.txt levelreq
	int32_t fillers = 0;  // the highest requirement of the socket fillers
	int32_t skills = 0;   // the highest requirement of the item's skill stats
	int32_t stat = 0;     // item_levelreq on the item
	int32_t automagic = 0;  // the automagic affix's requirement; D2R leaves it out on a crafted item
};

// The part of a non-crafted host that is its own, `record` being its unique or set row's requirement
constexpr auto Own(const Terms& t, int32_t record) noexcept -> int32_t {
	return std::max({t.affix, t.automagic, t.base, record, t.skills});
}

// D2R adds 10 + 3 per affix to a crafted item and keeps the affix part below the maximum level; PD2 adds nothing
constexpr auto Crafted(const Terms& t, int32_t maxLevel, bool bonus) noexcept -> int32_t {
	const int32_t affix = std::min(t.affix + (bonus ? 10 + 3 * t.affixes : 0), maxLevel - 1);
	return std::max(std::max({affix, t.base, t.fillers, t.skills}) + t.stat, 0);
}

// The player's requirement percent on a level, truncated toward zero as D2R does
constexpr auto WithPercent(int32_t level, int32_t percent) noexcept -> int32_t {
	return level + level * percent / 100;
}

// One entry of a mastery's requirement percent on the player: a passive mastery's stats sit on the layer of its
// passiveitype, and layer 0 is no item type
struct PercentEntry {
	int32_t layer = 0;
	int32_t value = 0;
};

// The sum of the entries whose layer is an item type the item belongs to
template <typename IsType>
constexpr auto PercentFor(const PercentEntry* entries, uint32_t count, IsType isType) noexcept -> int32_t {
	int32_t sum = 0;
	for (uint32_t i = 0; i < count; ++i) {
		if (entries[i].layer != 0 && isType(entries[i].layer)) {
			sum += entries[i].value;
		}
	}
	return sum;
}

struct HostLevels {
	int32_t d2r = 0;  // the model of D2R's level: other than D2R's own answer, the caller keeps D2R's
	int32_t pd2 = 0;
};

// An item that is not crafted but holds a crafted one: `shown` is D2R's requirement of it, `d2rFillers` and `pd2Fillers`
// its fillers' with and without the bonus, `own` the part of the item itself (affixes, unique or set row, base, skills),
// `percent` the two candidate requirement percents. The one that reproduces D2R's level applies.
constexpr auto Host(int32_t shown, int32_t d2rFillers, int32_t pd2Fillers, int32_t own, int32_t stat,
                    int32_t percentA = 0, int32_t percentB = 0) noexcept -> HostLevels {
	if (d2rFillers == pd2Fillers) {
		return {shown, shown};
	}
	const int32_t level = std::max(std::max(own, d2rFillers) + stat, 0);
	for (const int32_t p : {0, percentA, percentB}) {
		if (WithPercent(level, p) == shown) {
			return {shown, WithPercent(std::max(std::max(own, pd2Fillers) + stat, 0), p)};
		}
	}
	// the item's own part wins over the filler: D2R's level is PD2's. Else no percent explains D2R's level.
	return own > d2rFillers ? HostLevels {shown, shown} : HostLevels {level, shown};
}

}  // namespace pd2::craftedlevel
