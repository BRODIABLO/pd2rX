// core-rules: bind a Demonic Cube press to its two inputs (#2134), and which of the old item's stats a reroll keeps
// (BRODIABLO/Diablo#1492).
#pragma once

#include <cstdint>

namespace pd2::reroll {

// Runtime ids are unique among live items in a game. A peer naming the presser
// is only a candidate until its SDK cube proves ownership of both inputs.
struct Input {
	uint32_t id {};
	int32_t quantity {};
	bool operator==(const Input&) const = default;
};

struct Inputs {
	Input target, material;
	int count = 0;

	void Add(bool cube, uint32_t id, int32_t quantity) noexcept {
		(cube ? material : target) = {id, quantity};
		++count;
	}

	auto Valid() const noexcept -> bool {
		return count == 2 && target.quantity > 0 && material.quantity > 0 && target.id != material.id;
	}

	auto Matches(const Inputs& other) const noexcept -> bool {
		return Valid() && other.count == count && other.target == target && other.material == material;
	}
};

// The stats PD2's reroll (ProjectDiablo.dll 0x10366a20) copies to the new item, beside durability, quantity and sockets.
// pd2rX's itemstatcost ids; only the shiny one differs: PD2 reads its stat 270 and writes it back through its property
// 437, `shiny-appearance`. Both are item_shiny_appearance, 396 here.
constexpr uint32_t StatDefense = 31, StatDurability = 72, StatMaxDurability = 73, StatRequirements = 91,
                   StatIndestructible = 152, StatShiny = 396;

// The item's base values. The save keeps them, and a bonus the row gives (enhanced defense, `dur`) is not in them.
struct BaseStats {
	int32_t defense = 0, maxDurability = 0, durability = 0;
	bool operator==(const BaseStats&) const = default;
};

// The base values the new item gets in place of its own. An item without defense keeps the fresh one, as in PD2.
// `freshMaximum` is the fresh item's whole maximum durability, its row's `dur` roll included: six unique rows roll it, so
// the new maximum can be below the old current durability, which then stops at it.
constexpr auto KeptBase(const BaseStats& old, const BaseStats& fresh, int32_t freshMaximum) noexcept -> BaseStats {
	const int32_t maximum = old.maxDurability + freshMaximum - fresh.maxDurability;
	return {old.defense > 0 ? old.defense : fresh.defense, old.maxDurability,
	        maximum > 0 && old.durability > maximum ? maximum : old.durability};
}

// Totals over the item's own saved stat lists: what its row gives plus what a recipe added, never its socketed items.
struct OwnStats {
	int32_t requirements = 0, indestructible = 0, shiny = 0;

	constexpr void Add(uint32_t stat, int32_t value) noexcept {
		if (stat == StatRequirements) {
			requirements += value;
		} else if (stat == StatIndestructible) {
			indestructible += value;
		} else if (stat == StatShiny) {
			shiny += value;
		}
	}
	bool operator==(const OwnStats&) const = default;
};

// What the new item needs on top of its row's own bonuses to match the old one. PD2 writes the old total beside them, so
// a row with its own requirement bonus gets it twice there; here it does not. No row rolls these stats (they are fixed:
// tools/tests/test_reroll_rows.py), so the difference is exactly what a recipe added.
constexpr auto Missing(const OwnStats& old, const OwnStats& fresh) noexcept -> OwnStats {
	return {old.requirements != 0 ? old.requirements - fresh.requirements : 0,
	        old.indestructible > 0 && fresh.indestructible <= 0 ? 1 : 0,
	        old.shiny > 0 && fresh.shiny <= 0 ? old.shiny : 0};
}

// --- The new item's row, base and sockets (BRODIABLO/Diablo#1890) ---

// A row's `sock` property: how many sockets it can roll. No such property: 0 and 0.
struct SocketRange {
	int32_t minimum = 0, maximum = 0;
};

// The socket count to ask for as the item is made. The game takes only a count the row can roll, or one socket when the row
// rolls none; the old item's own count is written afterwards.
constexpr auto SocketsToMake(int32_t old, SocketRange row) noexcept -> int32_t {
	if (row.maximum > 0) {
		return old < row.minimum ? row.minimum : old > row.maximum ? row.maximum : old;
	}
	return old > 1 ? 1 : old;
}

// The game puts a row's bonuses on by itself only on that row's own base, and the SDK cannot ask for one set item among
// several on a base. Those are made without bonuses, and the row is put on them.
constexpr auto NeedsRowPutOn(bool set, uint32_t rowBase, uint32_t itemBase) noexcept -> bool { return set || rowBase != itemBase; }

// uniqueitems flags. A row outside the Chronicle on another base makes the blank: the game records nothing for it, and
// carry1 would clash with the one the player holds.
constexpr uint8_t UniqueCarryOne = 4, UniqueNoChronicle = 8;
constexpr auto MakesBlank(uint8_t flags, uint32_t rowBase, uint32_t itemBase) noexcept -> bool {
	return (flags & UniqueNoChronicle) != 0 && (flags & UniqueCarryOne) == 0 && rowBase != 0 && rowBase != itemBase;
}

struct Identity {
	uint32_t quality = 0, row = 0, code = 0, sockets = 0;
};

// Before the old item is paid: the new one is the same item, and has bonuses when its row gives any. `bonuses` counts all of
// its stats, so the `kept` properties added to it prove nothing about its row.
constexpr auto SameItem(const Identity& old, const Identity& fresh, bool rowHasBonuses, uint32_t bonuses, uint32_t kept = 0) noexcept
	-> bool {
	return fresh.quality == old.quality && fresh.row == old.row && fresh.code == old.code &&
	       (old.sockets == 0 || fresh.sockets == old.sockets) && (!rowHasBonuses || bonuses > kept);
}

}  // namespace pd2::reroll
