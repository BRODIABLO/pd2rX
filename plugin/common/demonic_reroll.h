// core-ui and core-rules: pd2rX, a Demonic Cube used on an item with a right click (BRODIABLO/Diablo#1497). core-ui judges the
// item and writes the lines; core-rules owns the one reroll (core-rules/item/reroll.h) and publishes it. No engine or SDK types,
// so plugin/tests/demonic_reroll_check.cpp covers it.
#pragma once

#include "cube_refusals.h"
#include "shard_odds.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace pd2rx::reroll {

// core-rules publishes this once its reroll is ready. SDK handles belong to the plugin that got them, so only the game and unit ids cross.
inline constexpr const char* ServiceProvider = "core-rules";
inline constexpr const char* ServiceName = "pd2rx.reroll.v2";
inline constexpr uint32_t ServiceVersion = 2;

struct RerollServiceV2 {
	uint32_t serviceSize;
	uint32_t serviceVersion;
	// Host, game thread: rerolls player unit `playerId`'s inventory item for one Demonic Cube of the stack `cubesId`, also in
	// that inventory. `game` is the item's own D2R game: unit ids start again in each game. False: nothing was used or changed. It checks neither corrupted nor mirrored: the caller does.
	bool (*reroll)(void* game, uint32_t playerId, uint32_t itemId, uint32_t cubesId) noexcept;
};

using pd2::cuberefuse::Code;
using pd2rx::shard::Coloured;

inline constexpr uint32_t DemonicCube = Code("imrn");
inline constexpr int OpReroll = 31;       // the cubemain op of its rows
inline constexpr int32_t TypeArmor = 50;  // itemtypes row armo

struct Facts {
	int quality = 0;
	bool row = false;  // an enabled reroll row takes the item
	bool mirrored = false, corrupted = false;
	bool armor = false;
	bool sockets = false;
	bool filled = false;  // items in its sockets: the new item then needs its own space beside the old one
	bool room = false;    // the inventory has that space
};

enum class Refusal : uint8_t { None, Quality, Never, Mirrored, Corrupted, NoRoom, Locked };

// What the player can see comes first, so an unidentified item tells no more than it must. The caller adds Locked.
constexpr auto Judge(const Facts& facts) noexcept -> Refusal {
	if (facts.quality != pd2::cuberefuse::QualitySet && facts.quality != pd2::cuberefuse::QualityUnique) {
		return Refusal::Quality;
	}
	if (!facts.row) {
		return Refusal::Never;
	}
	const pd2::cuberefuse::Item cube[] {{.quality = facts.quality, .mirrored = facts.mirrored, .corrupted = facts.corrupted}, {.code = DemonicCube}};
	switch (pd2::cuberefuse::Check(cube, 2)) {
	case pd2::cuberefuse::Refusal::None: return facts.filled && !facts.room ? Refusal::NoRoom : Refusal::None;
	case pd2::cuberefuse::Refusal::Mirrored: return Refusal::Mirrored;
	case pd2::cuberefuse::Refusal::RerollCorrupted: return Refusal::Corrupted;
	default: return Refusal::Never;
	}
}

inline auto RefusalText(Refusal refusal) noexcept -> std::string_view {
	switch (refusal) {
	case Refusal::Quality: return "Needs a unique or set item";
	case Refusal::Mirrored: return "Mirrored items cannot be changed";
	case Refusal::Corrupted: return "Corrupted items cannot be rerolled";
	case Refusal::NoRoom: return "No room to reroll this item";
	case Refusal::Locked: return "Unlock this inventory row to use this";
	default: return "This item cannot be rerolled";
	}
}

// Top to bottom, one line each
inline auto TargetText(Refusal refusal, const Facts& facts) -> std::string {
	using namespace pd2rx::shard;
	if (refusal != Refusal::None) {
		return Coloured(Red, RefusalText(refusal));
	}
	return Coloured(Gold, "Click to reroll this item") + "\n" +
	       Coloured(White, facts.armor ? "Rerolls its variable bonuses, defense is kept" : "Rerolls its variable bonuses") + "\n" +
	       (facts.sockets ? Coloured(White, "Sockets and socketed items are kept") + "\n" : std::string()) + Coloured(Red, "Current rolls are lost");
}

// The Demonic Cube's own lines
inline auto Description() -> std::string { return Coloured('5', "Right-click, then click a unique or set item to reroll it"); }
inline auto ArmedText() -> std::string {
	return Coloured(pd2rx::shard::Gold, "Now click a unique or set item to reroll") + "\n" + Coloured(pd2rx::shard::White, "Shift + click to keep using it");
}

}  // namespace pd2rx::reroll
