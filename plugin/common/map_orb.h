// core-ui: pd2rX, what a map orb can do to a map, from the cubemain rows that take the two (right-click map orbs,
// BRODIABLO/Diablo#1493). No engine types, so plugin/tests/map_orb_check.cpp covers it. The caller lists the rows of the
// orb whose first input takes the map's item type, whatever quality they ask for, in file order.
#pragma once

#include "cube_refusals.h"
#include "map_stack.h"
#include "shard_odds.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::orb {

using pd2::cuberefuse::Code;
using pd2rx::shard::Coloured;

inline constexpr uint32_t Arcane = Code("irma"), Zakarum = Code("irra"), Angelic = Code("urma"), Horadrim = Code("rrra"),
                          Destruction = Code("scou");
constexpr auto IsOrb(uint32_t code) noexcept -> bool {
	return code == Arcane || code == Zakarum || code == Angelic || code == Horadrim || code == Destruction;
}

// D2's quality numbers, as cubemain's compiled rows hold them
inline constexpr int Normal = 2, Magic = 4, Rare = 6;
constexpr auto Makes(int quality) noexcept -> bool { return quality == Normal || quality == Magic || quality == Rare; }

struct Row {
	int in = 0, out = 0;  // the map quality the row takes, and the one it makes
	const void* record = nullptr;
};

struct Facts {
	uint32_t orbCode = 0, code = 0;
	int quality = 0;
	bool mirrored = false, corrupted = false, fortified = false;
	bool stacked = false;
};

enum class Refusal : uint8_t {
	None,
	NotMap,
	WrongMap,
	Mirrored,
	Corrupted,
	NeedsNormal,
	NeedsMagic,
	NeedsRare,
	NeedsNormalOrMagic,
	NeedsMagicOrRare,
	Locked,
	NoRoom,
};

struct Plan {
	Refusal refusal = Refusal::WrongMap;
	const Row* row = nullptr;
};

// The "Needs a ..." line for the qualities an orb takes
constexpr auto Needs(bool normal, bool magic, bool rare) noexcept -> Refusal {
	if (normal) {
		return magic ? Refusal::NeedsNormalOrMagic : Refusal::NeedsNormal;
	}
	if (magic) {
		return rare ? Refusal::NeedsMagicOrRare : Refusal::NeedsMagic;
	}
	return rare ? Refusal::NeedsRare : Refusal::WrongMap;
}

// `corrupted`: the map's corrupted or corruptor stat is set (the recipes ask for a corruptor of 0). The rest of the
// refusals are the Cube's own (cube_refusals.h). The caller adds Locked and NoRoom, which need the inventory.
inline auto MakePlan(const std::vector<Row>& rows, const Facts& facts) noexcept -> Plan {
	if (!pd2::mapstack::IsMapCode(facts.code)) {
		return {Refusal::NotMap};
	}
	const pd2::cuberefuse::Item cube[] {
		{.code = facts.code, .quality = facts.quality, .mirrored = facts.mirrored, .corrupted = facts.corrupted, .fortified = facts.fortified},
		{.code = facts.orbCode}};
	const auto refused = pd2::cuberefuse::Check(cube, 2);
	if (refused == pd2::cuberefuse::Refusal::Mirrored) {
		return {Refusal::Mirrored};
	}
	if (refused != pd2::cuberefuse::Refusal::None) {
		return {Refusal::WrongMap};
	}
	if (facts.corrupted) {
		return {Refusal::Corrupted};
	}
	bool takes[3] {};
	for (const Row& row : rows) {
		if (!Makes(row.out)) {
			continue;
		}
		if (row.in == facts.quality) {
			return {Refusal::None, &row};
		}
		takes[0] |= row.in == Normal;
		takes[1] |= row.in == Magic;
		takes[2] |= row.in == Rare;
	}
	// a unique map is no orb's to change, whatever qualities the orb takes
	return {Makes(facts.quality) ? Needs(takes[0], takes[1], takes[2]) : Refusal::WrongMap};
}

inline auto RefusalText(Refusal refusal) noexcept -> std::string_view {
	switch (refusal) {
	case Refusal::NotMap: return "This only works on maps";
	case Refusal::Mirrored: return "Mirrored items cannot be changed";
	case Refusal::Corrupted: return "Corrupted maps cannot be changed";
	case Refusal::NeedsNormal: return "Needs a normal map";
	case Refusal::NeedsMagic: return "Needs a magic map";
	case Refusal::NeedsRare: return "Needs a rare map";
	case Refusal::NeedsNormalOrMagic: return "Needs a normal or magic map";
	case Refusal::NeedsMagicOrRare: return "Needs a magic or rare map";
	case Refusal::Locked: return "Unlock this inventory row to use this";
	case Refusal::NoRoom: return "No room for the new map";
	default: return "This does not work on this map";
	}
}

// Top to bottom, one line each
inline auto TargetText(const Plan& plan, const Facts& facts) -> std::string {
	using namespace pd2rx::shard;
	if (plan.refusal != Refusal::None) {
		return Coloured(Red, RefusalText(plan.refusal));
	}
	const int out = plan.row->out;
	std::string text = Coloured(Gold, out == Normal        ? "Click to make this map normal"
	                                  : out == facts.quality ? "Click to reroll this map"
	                                  : out == Magic         ? "Click to make this map magic"
	                                                         : "Click to make this map rare");
	if (out != Normal) {
		text += "\n" + Coloured(White, out == Magic ? "Random magic bonuses" : "Random rare bonuses");
	}
	if (facts.stacked) {
		text += "\n" + Coloured(White, "Uses one map from this stack");
	}
	if (facts.quality != Normal || facts.fortified) {
		text += "\n" + Coloured(Red, "Current bonuses are lost");
	}
	return text;
}

// The orb's own line
inline constexpr char Grey = '5';
inline auto Description() -> std::string { return Coloured(Grey, "Right-click, then click a map to use it"); }
inline auto ArmedText() -> std::string {
	return Coloured(pd2rx::shard::Gold, "Now click a map") + "\n" + Coloured(pd2rx::shard::White, "Shift + click to keep using it");
}

}  // namespace pd2rx::orb
