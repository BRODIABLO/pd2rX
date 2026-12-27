// core-ui: pd2rX, what a Puzzlebox, a Puzzlepiece or Larzuk's Malus does to an item, from the first cubemain row that takes
// the two (right-click sockets, BRODIABLO/Diablo#1495). No engine types, so plugin/tests/larzuk_sockets_check.cpp covers it.
#pragma once

#include "cube_refusals.h"
#include "shard_odds.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace pd2rx::sockets {

using pd2::cuberefuse::Code;
using pd2rx::shard::Coloured;

inline constexpr uint32_t Puzzlebox = Code("lbox"), Puzzlepiece = Code("lpp "), Malus = Code("lmal");
constexpr auto IsMaterial(uint32_t code) noexcept -> bool { return code == Puzzlebox || code == Puzzlepiece || code == Malus; }

// The row's `sock` roll; `most` 0: no row takes the item, or its row does something this part does not know
struct Row {
	int least = 0, most = 0;
};

struct Facts {
	uint32_t material = 0;
	int quality = 0;
	bool mirrored = false, hasSockets = false, throwingPotion = false;
	int limit = 0;  // the game's limit for the base and the item level (GameRuleService::getMaxSockets)
	int width = 0, height = 0;
};

enum class Refusal : uint8_t { None, HasSockets, UniqueOrSet, Never, Mirrored, Locked };

// What the item gets for a roll: the game's `sock` property cuts the roll to the item's limit, its inventory cells and 6
// (read at 0x3d14e0 in the mapped D2RLoader 1.4.2 image). The tooltip's range and the click both come from here.
constexpr auto Added(int roll, const Facts& facts) noexcept -> int {
	return std::max(0, std::min({std::max(roll, 1), facts.limit, facts.width * facts.height, 6}));
}

struct Plan {
	Refusal refusal = Refusal::Never;
	int least = 0, most = 0;  // the sockets the item can get
};

// The caller adds Locked, which needs the inventory
constexpr auto MakePlan(const Row& row, const Facts& facts) noexcept -> Plan {
	const pd2::cuberefuse::Item cube[] {
		{.quality = facts.quality, .mirrored = facts.mirrored, .throwingPotion = facts.throwingPotion}, {.code = facts.material}};
	const auto refused = pd2::cuberefuse::Check(cube, 2);
	if (refused == pd2::cuberefuse::Refusal::Mirrored) {
		return {Refusal::Mirrored};
	}
	if (facts.hasSockets) {
		return {Refusal::HasSockets};
	}
	if (refused == pd2::cuberefuse::Refusal::PuzzlepieceQuality) {
		return {Refusal::UniqueOrSet};
	}
	if (refused != pd2::cuberefuse::Refusal::None || row.least < 1 || row.most < row.least || Added(row.most, facts) < 1) {
		return {Refusal::Never};
	}
	return {Refusal::None, Added(row.least, facts), Added(row.most, facts)};
}

enum class Outcome : uint8_t { Done, NotAdded, NotTaken, Free };

// Sockets first, then the material, so a failure never costs one: `edit(n)` gives the item exactly n sockets, `take()` uses
// the material. When it cannot be taken the item goes back to none (Free: it could not, so it keeps them for nothing).
template <typename Edit, typename Take>
auto Commit(int count, Edit edit, Take take) -> Outcome {
	if (!edit(count)) {
		return Outcome::NotAdded;
	}
	if (take()) {
		return Outcome::Done;
	}
	return edit(0) ? Outcome::NotTaken : Outcome::Free;
}

inline auto RefusalText(Refusal refusal) noexcept -> std::string_view {
	switch (refusal) {
	case Refusal::HasSockets: return "Already has sockets";
	case Refusal::UniqueOrSet: return "Does not work with uniques and sets";
	case Refusal::Mirrored: return "Mirrored items cannot be changed";
	case Refusal::Locked: return "Unlock this inventory row to use this";
	default: return "This item cannot have sockets";
	}
}

// Top to bottom, one line each
inline auto TargetText(const Plan& plan, uint32_t material) -> std::string {
	using namespace pd2rx::shard;
	if (plan.refusal != Refusal::None) {
		return Coloured(Red, RefusalText(plan.refusal));
	}
	const std::string range = plan.most == 1            ? "Adds 1 socket"
	                          : plan.least == plan.most ? "Adds " + std::to_string(plan.most) + " sockets"
	                                                    : "Adds " + std::to_string(plan.least) + "-" + std::to_string(plan.most) + " sockets";
	return Coloured(Gold, material == Malus ? "Click to add a socket" : "Click to add sockets") + "\n" + Coloured(White, range);
}

// The material's own line
inline auto Description(uint32_t material) -> std::string {
	return Coloured('5', material == Malus ? "Right-click, then click an item to add a socket" : "Right-click, then click an item to add sockets");
}
inline auto ArmedText(uint32_t material, int quantity) -> std::string {
	std::string text = Coloured(pd2rx::shard::Gold, material == Malus ? "Now click an item to add a socket" : "Now click an item to add sockets");
	if (quantity > 1) {
		text += "\n" + Coloured(pd2rx::shard::White, "Shift + click to keep using it");
	}
	return text;
}

}  // namespace pd2rx::sockets
