// core-ui: pd2rX, what a Worldstone Shard can do to an item, from the cubemain rows that take the two (right-click corruption).
// No engine types, so plugin/tests/shard_odds_check.cpp covers it. The caller lists the matching rows in file order.
//
// The Cube runs a corruption as two rows: the first (op 18, corruptor stat equal to 0) rolls `corruptnum`, and the next
// is the first op 16 row whose value is at or above that roll (D2R's matcher on D2RLoader 1.4.2: roll <= value passes).
// An op 30 row ahead of the roll row refuses the item.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::shard {

inline constexpr int OpOutcome = 16, OpRoll = 18, OpRefuse = 30;

enum class Kind : uint8_t { Bonus, Sockets, Magic, Rare, Set, Unique, Unsupported, Count };

// The item quality a row makes -> its kind (D2's quality numbers)
constexpr auto KindOfQuality(int quality) noexcept -> Kind {
	return quality == 4 ? Kind::Magic : quality == 5 ? Kind::Set : quality == 6 ? Kind::Rare : quality == 7 ? Kind::Unique : Kind::Unsupported;
}
// A row that makes an item. Its output type in the compiled record: 0xff the target's own class (usetype), 0xfc an item by its
// code ("m33,uni"); 0xfd is an item type, which no enabled shard row uses
constexpr auto KindOfOutput(uint8_t type, int quality) noexcept -> Kind {
	return type == 0xff || type == 0xfc ? KindOfQuality(quality) : Kind::Unsupported;
}
// A new item replaces the target; the others change it
constexpr auto Replaces(Kind kind) noexcept -> bool { return kind >= Kind::Magic && kind <= Kind::Unique; }

struct Row {
	int op = 0;
	int value = 0;
	int rollMin = 0, rollMax = 0;  // op 18: what it rolls
	Kind kind = Kind::Unsupported;
	const void* record = nullptr;
};

enum class Refusal : uint8_t { None, Corrupted, NoRecipe, Normal, Locked, CubeOnly, Stacked, Mirrored };

struct Plan {
	Refusal refusal = Refusal::NoRecipe;
	const Row* roll = nullptr;
};

// `corrupted`: the item's corrupted or corruptor stat is set. `mirrored`: the Cube refuses it for every recipe (cube_refusals.h).
inline auto MakePlan(const std::vector<Row>& rows, bool corrupted, bool mirrored = false, bool unique = false) noexcept -> Plan {
	if (mirrored) {
		return {Refusal::Mirrored};
	}
	if (corrupted) {
		return {Refusal::Corrupted};
	}
	for (const Row& row : rows) {
		if (row.op == OpRefuse) {
			return {unique ? Refusal::NoRecipe : Refusal::Normal};  // op 30: a white map, or a unique one
		}
		if (row.op == OpOutcome && row.value >= 0) {
			return {Refusal::CubeOnly};  // the Cube would run an outcome with no roll: not a corruption we know
		}
		if (row.op != OpRoll || row.value != 0) {
			continue;
		}
		if (row.rollMin < 1 || row.rollMax < row.rollMin) {
			return {Refusal::CubeOnly};
		}
		if (std::none_of(rows.begin(), rows.end(), [](const Row& r) { return r.op == OpOutcome; })) {
			return {Refusal::NoRecipe};  // unique maps: the Cube would roll and then change nothing
		}
		int top = row.rollMin - 1;
		for (const Row& outcome : rows) {
			if (outcome.op == OpOutcome && outcome.value > top) {
				if (outcome.kind == Kind::Unsupported) {
					return {Refusal::CubeOnly};
				}
				top = outcome.value;
			}
		}
		// a roll no outcome takes would spend the shard for nothing
		return top >= row.rollMax ? Plan {Refusal::None, &row} : Plan {Refusal::CubeOnly};
	}
	return {};
}

inline auto Pick(const std::vector<Row>& rows, int roll) noexcept -> const Row* {
	const auto it = std::find_if(rows.begin(), rows.end(), [roll](const Row& r) { return r.op == OpOutcome && roll <= r.value; });
	return it != rows.end() ? &*it : nullptr;
}

struct Odds {
	int rolls[static_cast<int>(Kind::Count)] {};
	int total = 0;
};

inline auto Count(const std::vector<Row>& rows, const Row& roll) noexcept -> Odds {
	Odds odds;
	odds.total = roll.rollMax - roll.rollMin + 1;
	int top = roll.rollMin - 1;
	for (const Row& row : rows) {
		const int to = std::min(row.value, roll.rollMax);
		if (row.op == OpOutcome && to > top) {
			odds.rolls[static_cast<int>(row.kind)] += to - top;
			top = to;
		}
	}
	return odds;
}

// "25%", or one decimal when the share is not whole ("1%", "0.9%"); never "0%" for something that can happen
inline auto Percent(int part, int total) -> std::string {
	const int tenths = std::max(1, (part * 1000 + total / 2) / total);
	return std::to_string(tenths / 10) + (tenths % 10 != 0 ? "." + std::to_string(tenths % 10) : "") + "%";
}

// The tooltip's colour code: U+E07E plus the code character
inline constexpr std::string_view Lead = "\xEE\x81\xBE";
inline auto Coloured(char code, std::string_view text) -> std::string { return std::string(Lead) + code + std::string(text); }
inline constexpr char White = '0', Red = '1', Gold = '4';

struct Target {
	bool map = false;
	bool filled = false;  // items in its sockets: a replaced item takes them along
	bool socketless = false;  // the game's socket limit for it is 0: a `sock` row lands nothing
};

inline auto RefusalText(Refusal refusal) -> std::string_view {
	switch (refusal) {
	case Refusal::Corrupted: return "Already corrupted";
	case Refusal::Mirrored: return "Mirrored items cannot be corrupted";
	case Refusal::Normal: return "White maps cannot be corrupted";
	case Refusal::Locked: return "Unlock this inventory row to corrupt it";
	case Refusal::Stacked: return "Split this stack to corrupt one";
	case Refusal::CubeOnly: return "Use the Horadric Cube to corrupt this";
	default: return "This shard cannot corrupt this item";
	}
}

// Top to bottom, one line each
inline auto TargetText(const Plan& plan, const std::vector<Row>& rows, Target target) -> std::string {
	if (plan.refusal != Refusal::None) {
		return Coloured(Red, RefusalText(plan.refusal));
	}
	const Odds odds = Count(rows, *plan.roll);
	std::string out = Coloured(Gold, "Click to corrupt");
	const auto line = [&](Kind kind, char code, const std::string& what) {
		if (const int part = odds.rolls[static_cast<int>(kind)]; part > 0) {
			out += "\n" + Coloured(code, Percent(part, odds.total) + " - " + what);
		}
	};
	const std::string noun = target.map ? "map" : "item";
	const std::string lost = target.filled ? ", socketed items are lost" : "";
	line(Kind::Magic, Red, "Replaced by a magic " + noun + lost);
	line(Kind::Rare, Red, std::string("Replaced by a random rare with ") + (target.socketless ? "a corrupted bonus" : "sockets or a corrupted bonus") + lost);
	line(Kind::Set, Red, "Replaced by a set " + noun + lost);
	line(Kind::Unique, target.map ? Gold : Red, "Replaced by a unique " + noun + lost);
	line(Kind::Sockets, White, target.socketless ? "No change" : "Adds sockets");
	line(Kind::Bonus, White, "Adds a corrupted bonus");
	return out;
}

}  // namespace pd2rx::shard
