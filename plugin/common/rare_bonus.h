// core-rules, core-ui: pd2rX, gives a rare that a Worldstone Shard just made its corruption bonus, as PD2's Cube does after every "destroyed
// (rare)" row (BRODIABLO/Diablo#2086, docs/pd2/shard-rare-bonus.md). core-rules runs it for a Cube press and core-ui for a
// right click. The roll is rare_bonus_walk.h; this file reads the compiled rows and the item.
//
// The merge marks the rare in the row itself (`corrupt` 100, `corruptnum` 3001). Those mods would add up with the bonus
// row's own `corrupt` and `corruptnum`, so a caller makes the rare without them (WithoutMark) and Give puts them on only
// when no bonus row matches: the rare is always corrupted. If this code is off, the row's own mark still is on the item.
#pragma once

#include "cube_input_match.h"
#include "cube_recipes.h"
#include "pd2_engine.h"
#include "rare_bonus_walk.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <random>

namespace pd2rx::rarebonus {

inline constexpr int32_t StatCorrupted = 413, StatCorruptor = 414;
inline constexpr int Mods = 5;
inline constexpr uint8_t OpOutcome = 16, OutputUseType = 0xff, QualityRare = 6;

// PD2's own test of the row: it makes a rare of the target's type and has no third mod
inline auto OutputIsRare(const uint8_t* row) noexcept -> bool {
	using namespace d2r::rva;
	return row[CubeOutType] == OutputUseType && row[CubeOutQuality] == QualityRare &&
	       d2r::At<int32_t>(row, CubeOutMods + 2 * CubeModSize) == -1;
}

// A "destroyed (rare)" row of a Worldstone Shard: the only enabled rows with these three are the ones PD2 tags `ladder` 3
inline auto MakesShardRare(const uint8_t* row) noexcept -> bool {
	using namespace d2r::rva;
	return row[CubeOp] == OpOutcome && d2r::At<int32_t>(row, CubeParam) == StatCorruptor && OutputIsRare(row);
}

struct alignas(16) Record {
	std::array<uint8_t, d2r::rva::CubeRecordSize> bytes;
};
// The row without its output's mods
inline auto WithoutMark(const uint8_t* row) noexcept -> Record {
	using namespace d2r::rva;
	Record copy;
	std::memcpy(copy.bytes.data(), row, copy.bytes.size());
	constexpr int32_t none = -1;
	for (int m = 0; m < Mods; ++m) {
		std::memcpy(copy.bytes.data() + CubeOutMods + m * CubeModSize, &none, sizeof(none));
	}
	return copy;
}

inline void PutMods(d2r::Unit* item, const uint8_t* row) noexcept {
	using namespace d2r::rva;
	for (int m = 0; m < Mods; ++m) {
		const uint8_t* mod = row + CubeOutMods + m * CubeModSize;
		if (d2r::At<int32_t>(mod, 0) == -1) {
			return;
		}
		int32_t property[4] = {d2r::At<int32_t>(mod, 0), d2r::At<int16_t>(mod, 4), d2r::At<int16_t>(mod, 6), d2r::At<int16_t>(mod, 8)};
		d2r::Engine<void (*)(d2r::Unit*, int32_t*) noexcept>(d2r::sig::ApplyCubeMod)(item, property);
	}
}

// `item`: the rare that `made` (the row as the table has it) gave without its mark. The value of the bonus row, or 0 when
// none matched and the item only got the mark, or -1 when it was corrupted already and nothing was done.
inline auto Give(uint32_t dataFlag, d2r::Unit* item, const uint8_t* made) noexcept -> int32_t {
	using namespace d2r::rva;
	if (d2r::Engine<int32_t (*)(d2r::Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, StatCorrupted, 0) != 0) {
		return -1;
	}
	static thread_local std::minstd_rand engine {std::random_device {}()};
	const auto random = [] { return std::uniform_int_distribution<int> {0, 0x3fffffff}(engine); };
	const auto recipes = pd2::cuberecipes::Get(dataFlag);
	Walk walk;
	for (int32_t i = 0; i < recipes->Count(); ++i) {
		const uint8_t* row = recipes->Row(i);
		if (row == nullptr || row[CubeEnabled] == 0 || (row[CubeOp] != OpOutcome && row[CubeOp] != 18) ||
		    d2r::At<int32_t>(row, CubeParam) != StatCorruptor || d2r::At<int32_t>(row, CubeValue) == 0 ||
		    !pd2::CorruptionShardOk(dataFlag, row) || !pd2::CubeInputMatches(row + CubeInputs, item)) {
			continue;
		}
		if (const int32_t value = d2r::At<int32_t>(row, CubeValue); walk.Take(value, OutputIsRare(row), random)) {
			PutMods(item, row);
			return value;
		}
	}
	PutMods(item, made);
	return 0;
}

}  // namespace pd2rx::rarebonus
